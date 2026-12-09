#include "CollabDialog.h"

#include <algorithm>
#include <cstdio>

#include "GuiModel.h"
#include "Icons.h"
#include "Sdk.h"
#include "Theme.h"
#include "Utf.h"

namespace {
constexpr float kInputH = 34.0f;

std::string TrimAscii(const std::wstring& w) {
  std::string s = Narrow(w);
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::wstring FormatBytesW(int64_t bytes) {
  if (bytes <= 0) return L"0 MB";
  double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
  if (mb >= 1024.0) {
    wchar_t buf[32];
    swprintf_s(buf, L"%.2f GB", mb / 1024.0);
    return buf;
  }
  wchar_t buf[32];
  swprintf_s(buf, L"%.1f MB", mb);
  return buf;
}

std::wstring CloudPlanLabelW(const CloudStatusInfo& st) {
  if (st.cloudAddon == "cloud_team") return tx("Cloud Team · 60GB · 최대 5명 (방장 구독)");
  if (st.cloudAddon == "cloud_basic") return tx("Cloud Basic · 20GB · 최대 2명 (방장 구독)");
  if (st.canHostCloud) return tx("Cloud 호스팅 활성화 · 최대 {0}명", {std::to_wstring(st.maxMembers)});
  return tx("미구독 (초대받은 프로젝트는 무료 플랜에서도 협업 가능)");
}
}  // namespace

// ---------------------------------------------------------------------------------------------------
// CollabProjectPickerDialog

void CollabProjectPickerDialog::open(std::vector<LocalEntry> locals) {
  locals_ = std::move(locals);
  // Current project first, then cloud-linked ones, keeping the recent-first order otherwise.
  std::stable_sort(locals_.begin(), locals_.end(), [](const LocalEntry& a, const LocalEntry& b) {
    if (a.isCurrent != b.isCurrent) return a.isCurrent;
    return a.cloudLinked && !b.cloudLinked;
  });
  cloudOnly_.clear();
  cloudLoaded_ = false;
  cloudError_.clear();
  ModalDialog::show();
  fetchCloudProjects();
}

bool CollabProjectPickerDialog::key(UINT vk) {
  if (!open_) return false;
  if (vk == VK_ESCAPE) {
    close();
    return true;
  }
  return ModalDialog::key(vk);
}

void CollabProjectPickerDialog::fetchCloudProjects() {
  if (!h_.paths || !h_.account || !h_.account->loggedIn || h_.account->token.empty()) {
    cloudLoaded_ = true;
    return;
  }
  if (busy_) return;  // reopened while the previous fetch runs: that result fills the list
  busy_ = true;
  std::wstring baseUrl = ResolveApiBaseUrl(*h_.paths);
  std::string token = h_.account->token;
  AppPaths paths = *h_.paths;
  RunInBackground(h_.window, [this, baseUrl, token, paths]() -> std::function<void()> {
    CloudStatusInfo st = CollabFetchStatus(baseUrl, token);
    std::vector<CloudProjectInfo> missing;
    if (st.ok)
      for (const CloudProjectInfo& cp : st.projects)
        if (FindLocalProjectByCloudId(paths, cp.id).empty()) missing.push_back(cp);
    return [this, ok = st.ok, err = st.error, missing = std::move(missing)]() mutable {
      busy_ = false;
      cloudLoaded_ = true;
      cloudOnly_ = std::move(missing);
      cloudError_ = ok ? L"" : err;
      if (invalidate_) invalidate_();
    };
  });
}

void CollabProjectPickerDialog::paintBody() {
  Gfx& g = *gfx_;

  g.text(tx("이 PC의 프로젝트 ({0})", {std::to_wstring(locals_.size())}), take(20), {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  gap(6);
  if (locals_.empty()) {
    note(tx("아직 프로젝트가 없습니다. 새 프로젝트를 만든 뒤 협업을 시작하세요."), theme::paper2, theme::muted, theme::rule);
  }
  for (const LocalEntry& e : locals_) {
    RectF r = take(52);
    bool hover = r.contains(mouseX_, mouseY_);
    g.fillRound(r, theme::radiusInner, hover ? theme::paper3 : theme::paper2);
    g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner,
                  e.cloudLinked ? theme::accent : (hover ? theme::ruleStrong : theme::rule));
    DrawGlyph(g, e.cloudLinked ? Glyph::Sparkles : Glyph::Folder, r.x + 22, r.y + 26, 15,
              e.cloudLinked ? theme::accent : theme::ink2);
    g.text(e.name, {r.x + 40, r.y + 7, r.w - 150, 20}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    std::wstring sub = e.cloudLinked ? tx("클라우드 연결됨 · 바로 실시간 협업") : tx("로컬 전용 · 클라우드에 올려 협업 시작");
    if (e.isCurrent) sub = tx("현재 열린 프로젝트") + L" · " + sub;
    g.text(sub, {r.x + 40, r.y + 27, r.w - 150, 18}, {11.5f}, e.cloudLinked ? theme::accent : theme::muted);
    int idx = e.index;
    button({r.right() - 96, r.y + 10, 86, 32}, tx("선택"), e.cloudLinked ? Btn::Primary : Btn::Ghost, !busy_, [this, idx] {
      close();
      if (onPickLocal) onPickLocal(idx);
    }, Glyph::Check, false, 12.5f);
    gap(6);
  }

  gap(10);
  g.text(tx("참여 중인 클라우드 프로젝트"), take(20), {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  gap(6);
  if (!cloudLoaded_) {
    note(tx("클라우드 프로젝트 목록을 불러오는 중입니다..."), theme::paper2, theme::muted, theme::rule);
    return;
  }
  if (!cloudError_.empty()) {
    note(cloudError_, 0x22E06C75, theme::rose);
    return;
  }
  if (cloudOnly_.empty()) {
    note(tx("이 PC에 없는 클라우드 프로젝트가 없습니다. 팀원의 초대를 수락하면 여기에 표시됩니다."), theme::paper2, theme::muted, theme::rule);
    return;
  }
  for (const CloudProjectInfo& cp : cloudOnly_) {
    RectF r = take(52);
    g.fillRound(r, theme::radiusInner, theme::paper2);
    g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, theme::rule);
    DrawGlyph(g, Glyph::Download, r.x + 22, r.y + 26, 15, theme::ink2);
    g.text(Widen(cp.name), {r.x + 40, r.y + 7, r.w - 150, 20}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(tx("방장: {0} · 멤버 {1}명 · 접속 {2}명",
              {Widen(cp.ownerNickname.empty() ? cp.ownerUsername : cp.ownerNickname), std::to_wstring(cp.memberCount),
               std::to_wstring(cp.onlineCount)}),
           {r.x + 40, r.y + 27, r.w - 150, 18}, {11.5f}, theme::muted);
    std::string pid = cp.id, role = cp.role;
    button({r.right() - 96, r.y + 10, 86, 32}, tx("가져오기"), Btn::Primary, !busy_, [this, pid, role] {
      close();
      if (onPickCloud) onPickCloud(pid, role);
    }, Glyph::Download, false, 12.5f);
    gap(6);
  }
}

// ---------------------------------------------------------------------------------------------------
// NotificationDialog

void NotificationDialog::show() {
  status_.clear();
  statusError_ = false;
  ModalDialog::show();
  refresh();
}

bool NotificationDialog::key(UINT vk) {
  if (!open_) return false;
  if (vk == VK_ESCAPE) {
    close();
    return true;
  }
  return ModalDialog::key(vk);
}

void NotificationDialog::refresh() {
  if (!h_.paths || !h_.account || !h_.account->loggedIn || h_.account->token.empty()) {
    items_.clear();
    if (onUnreadChanged) onUnreadChanged(0);
    if (invalidate_) invalidate_();
    return;
  }
  if (busy_) {
    refreshQueued_ = true;
    return;
  }
  busy_ = true;
  std::wstring baseUrl = ResolveApiBaseUrl(*h_.paths);
  std::string token = h_.account->token;
  if (invalidate_) invalidate_();

  RunInBackground(h_.window, [this, baseUrl, token]() -> std::function<void()> {
    CollabNotificationsResult res = CollabFetchNotifications(baseUrl, token);
    return [this, res = std::move(res)]() mutable {
      busy_ = false;
      if (res.ok) {
        items_ = std::move(res.notifications);
        if (onUnreadChanged) onUnreadChanged(res.unreadCount);
      } else if (!res.error.empty()) {
        status_ = res.error;
        statusError_ = true;
      }
      if (invalidate_) invalidate_();
      runQueuedRefresh();
    };
  });
}

void NotificationDialog::runQueuedRefresh() {
  if (!refreshQueued_) return;
  refreshQueued_ = false;
  if (open_) refresh();
}

void NotificationDialog::respond(int64_t invitationId, bool accept) {
  if (busy_ || !h_.paths || !h_.account || !h_.account->loggedIn) return;
  busy_ = true;
  status_.clear();
  statusError_ = false;
  std::wstring baseUrl = ResolveApiBaseUrl(*h_.paths);
  std::string token = h_.account->token;
  if (invalidate_) invalidate_();

  RunInBackground(h_.window, [this, baseUrl, token, invitationId, accept]() -> std::function<void()> {
    std::string projName;
    CollabSimpleResult res = CollabRespondInvitation(baseUrl, token, invitationId, accept, projName);
    CollabNotificationsResult listRes = CollabFetchNotifications(baseUrl, token);
    return [this, res = std::move(res), listRes = std::move(listRes), projName, accept]() mutable {
      busy_ = false;
      if (listRes.ok) {
        items_ = std::move(listRes.notifications);
        if (onUnreadChanged) onUnreadChanged(listRes.unreadCount);
      }
      if (!res.ok) {
        status_ = res.message;
        statusError_ = true;
        if (invalidate_) invalidate_();
        runQueuedRefresh();
        return;
      }
      status_ = res.message;
      statusError_ = false;
      if (accept && !res.stringValue.empty() && onAcceptedProject) {
        std::string pid = res.stringValue;
        close();
        onAcceptedProject(pid, projName);
        return;
      }
      if (invalidate_) invalidate_();
      runQueuedRefresh();
    };
  });
}

void NotificationDialog::markAllRead() {
  if (busy_ || !h_.paths || !h_.account || !h_.account->loggedIn) return;
  busy_ = true;
  std::wstring baseUrl = ResolveApiBaseUrl(*h_.paths);
  std::string token = h_.account->token;
  if (invalidate_) invalidate_();

  RunInBackground(h_.window, [this, baseUrl, token]() -> std::function<void()> {
    CollabMarkNotificationsRead(baseUrl, token);
    CollabNotificationsResult listRes = CollabFetchNotifications(baseUrl, token);
    return [this, listRes = std::move(listRes)]() mutable {
      busy_ = false;
      if (listRes.ok) {
        items_ = std::move(listRes.notifications);
        if (onUnreadChanged) onUnreadChanged(listRes.unreadCount);
      }
      if (invalidate_) invalidate_();
      runQueuedRefresh();
    };
  });
}

void NotificationDialog::paintBody() {
  Gfx& g = *gfx_;
  bool loggedIn = h_.account && h_.account->loggedIn;
  if (!loggedIn) {
    note(tx("협업 초대와 알림을 받으려면 먼저 RenNode 계정에 로그인해 주세요."), theme::paper2, theme::ink2, theme::rule);
    RectF b = take(36);
    button(b, tx("로그인 창 열기"), Btn::Primary, false, [this] {
      close();
      if (onOpenAccount) onOpenAccount();
    }, Glyph::User, true);
    gap(12);
    return;
  }

  // Top action strip
  {
    RectF bar = take(32);
    auto cols = split(bar, 2, 8);
    button(cols[0], tx("모두 읽음 처리"), Btn::Ghost, false, [this] { markAllRead(); }, Glyph::Check, true, 12.5f);
    button(cols[1], tx("새로고침"), Btn::Ghost, false, [this] { refresh(); }, Glyph::RotateCcw, true, 12.5f);
    gap(10);
  }

  if (!status_.empty()) {
    note(status_, statusError_ ? 0x22E06C75 : 0x2268B684, statusError_ ? theme::rose : theme::accent);
  }

  if (items_.empty()) {
    note(tx("도착한 알림이 없습니다. 다른 사용자가 내 아이디로 협업 초대를 보내면 여기에 즉시 표시됩니다."),
         theme::paper2, theme::muted, theme::rule);
    return;
  }

  for (const NotificationItem& n : items_) {
    bool isPendingInvite = (n.type == "team_invite" && n.invitationStatus == "pending" && n.invitationId > 0);
    float cardH = isPendingInvite ? 114.0f : 72.0f;
    RectF r = take(cardH);
    uint32_t bg = n.isRead ? theme::paper2 : theme::paper3;
    uint32_t bd = isPendingInvite ? theme::accent : theme::rule;
    g.fillRound(r, theme::radiusInner, bg);
    g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, bd);

    float tx0 = r.x + 14.0f;
    if (!n.isRead) {
      g.fillRound({r.x + 12.0f, r.y + 18.0f, 7.0f, 7.0f}, 3.5f, theme::rose);
      tx0 = r.x + 26.0f;
    }
    g.text(Widen(n.title), {tx0, r.y + 10.0f, r.right() - tx0 - 110.0f, 20.0f},
           {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);

    // Status pill on top-right
    std::wstring badge;
    uint32_t badgeBg = theme::paper3, badgeFg = theme::muted;
    if (n.type == "team_invite") {
      if (n.invitationStatus == "pending") {
        badge = tx("수락 대기");
        badgeBg = theme::accentSoft;
        badgeFg = theme::accent;
      } else if (n.invitationStatus == "accepted") {
        badge = tx("수락됨");
        badgeBg = 0x2668B684;
        badgeFg = 0xFF68B684;
      } else if (n.invitationStatus == "declined") {
        badge = tx("거절됨");
        badgeBg = 0x22E06C75;
        badgeFg = theme::rose;
      } else if (n.invitationStatus == "revoked") {
        badge = tx("취소됨");
      }
    }
    if (!badge.empty()) {
      float bw = g.measure(badge, {11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 16.0f;
      RectF br{r.right() - 12.0f - bw, r.y + 10.0f, bw, 20.0f};
      g.fillRound(br, 5, badgeBg);
      g.text(badge, br, {11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, badgeFg, TextAlign::Center);
    }

    g.text(Widen(n.body), {r.x + 14.0f, r.y + 34.0f, r.w - 28.0f, 22.0f}, {12.5f}, theme::ink2);

    if (isPendingInvite) {
      g.text(tx("무료 플랜 계정도 수락 시 즉시 협업 참여 가능"),
             {r.x + 14.0f, r.y + 56.0f, r.w - 28.0f, 16.0f}, {11.5f}, theme::muted);
      RectF btnRow{r.x + 14.0f, r.y + 76.0f, r.w - 28.0f, 28.0f};
      auto cols = split(btnRow, 2, 8);
      int64_t invId = n.invitationId;
      button(cols[0], tx("수락하고 프로젝트 열기"), Btn::Primary, true, [this, invId] { respond(invId, true); },
             Glyph::Check, true, 12.5f);
      button(cols[1], tx("거절"), Btn::Ghost, false, [this, invId] { respond(invId, false); },
             Glyph::Close, true, 12.5f);
    }
    gap(8);
  }
}

// ---------------------------------------------------------------------------------------------------
// CollabDialog

void CollabDialog::show() {
  feedback_.clear();
  feedbackError_ = false;
  ModalDialog::show();
  refresh();
}

bool CollabDialog::key(UINT vk) {
  if (!open_) return false;
  if (vk == VK_ESCAPE) {
    close();
    return true;
  }
  return ModalDialog::key(vk);
}

void CollabDialog::refresh() {
  if (!h_.paths || !h_.account || !h_.account->loggedIn || h_.account->token.empty()) {
    statusInfo_ = CloudStatusInfo{};
    detail_ = CloudProjectDetail{};
    if (invalidate_) invalidate_();
    return;
  }
  if (busy_) return;  // a request is already running; its result refreshes the dialog
  busy_ = true;
  std::wstring baseUrl = ResolveApiBaseUrl(*h_.paths);
  std::string token = h_.account->token;
  std::string linkedPid = hasActiveLink_ ? activeLink_.cloudProjectId : "";
  if (invalidate_) invalidate_();

  RunInBackground(h_.window, [this, baseUrl, token, linkedPid]() -> std::function<void()> {
    CloudStatusInfo st = CollabFetchStatus(baseUrl, token);
    CloudProjectDetail det;
    if (st.ok && !linkedPid.empty()) {
      det = CollabFetchProject(baseUrl, token, linkedPid);
    }
    return [this, st = std::move(st), det = std::move(det)]() mutable {
      busy_ = false;
      statusInfo_ = std::move(st);
      detail_ = std::move(det);
      if (!statusInfo_.ok && !statusInfo_.error.empty()) {
        feedback_ = statusInfo_.error;
        feedbackError_ = true;
      }
      if (invalidate_) invalidate_();
    };
  });
}

void CollabDialog::sendInvite() {
  std::string uname = TrimAscii(inviteUsername_);
  if (uname.empty()) {
    feedback_ = tx("초대할 팀원의 사용자 아이디(ID)를 입력해 주세요.");
    feedbackError_ = true;
    if (invalidate_) invalidate_();
    return;
  }
  if (!hasActiveLink_ || activeLink_.cloudProjectId.empty() || !h_.paths || !h_.account) return;
  busy_ = true;
  feedback_.clear();
  feedbackError_ = false;
  editor_->end();
  std::wstring baseUrl = ResolveApiBaseUrl(*h_.paths);
  std::string token = h_.account->token;
  std::string pid = activeLink_.cloudProjectId;
  if (invalidate_) invalidate_();

  RunInBackground(h_.window, [this, baseUrl, token, pid, uname]() -> std::function<void()> {
    CollabSimpleResult r = CollabInviteUser(baseUrl, token, pid, uname);
    CloudProjectDetail det;
    if (r.ok) det = CollabFetchProject(baseUrl, token, pid);
    return [this, r = std::move(r), det = std::move(det)]() mutable {
      busy_ = false;
      feedback_ = r.message;
      feedbackError_ = !r.ok;
      if (r.ok) {
        inviteUsername_.clear();
        if (det.ok) detail_ = std::move(det);
      }
      if (invalidate_) invalidate_();
    };
  });
}

void CollabDialog::revokeInvite(int64_t invId) {
  if (!hasActiveLink_ || !h_.paths || !h_.account) return;
  busy_ = true;
  std::wstring baseUrl = ResolveApiBaseUrl(*h_.paths);
  std::string token = h_.account->token;
  std::string pid = activeLink_.cloudProjectId;
  if (invalidate_) invalidate_();

  RunInBackground(h_.window, [this, baseUrl, token, pid, invId]() -> std::function<void()> {
    CollabSimpleResult r = CollabRevokeInvitation(baseUrl, token, pid, invId);
    CloudProjectDetail det = CollabFetchProject(baseUrl, token, pid);
    return [this, r = std::move(r), det = std::move(det)]() mutable {
      busy_ = false;
      if (det.ok) detail_ = std::move(det);
      if (!r.ok) {
        feedback_ = r.message;
        feedbackError_ = true;
      }
      if (invalidate_) invalidate_();
    };
  });
}

void CollabDialog::removeMember(int64_t userId, bool isSelf) {
  if (!hasActiveLink_ || !h_.paths || !h_.account) return;
  busy_ = true;
  std::wstring baseUrl = ResolveApiBaseUrl(*h_.paths);
  std::string token = h_.account->token;
  std::string pid = activeLink_.cloudProjectId;
  if (invalidate_) invalidate_();

  RunInBackground(h_.window, [this, baseUrl, token, pid, userId, isSelf]() -> std::function<void()> {
    CollabSimpleResult r = CollabRemoveMember(baseUrl, token, pid, userId);
    CloudProjectDetail det;
    if (r.ok && !isSelf) det = CollabFetchProject(baseUrl, token, pid);
    return [this, r = std::move(r), det = std::move(det), isSelf]() mutable {
      busy_ = false;
      if (!r.ok) {
        feedback_ = r.message;
        feedbackError_ = true;
        if (invalidate_) invalidate_();
        return;
      }
      if (isSelf) {
        if (onUnlinkCurrentProject) onUnlinkCurrentProject();
        refresh();
      } else {
        if (det.ok) detail_ = std::move(det);
        feedback_ = tx("팀원을 프로젝트에서 내보냈습니다.");
        feedbackError_ = false;
      }
      if (invalidate_) invalidate_();
    };
  });
}

void CollabDialog::paintBody() {
  Gfx& g = *gfx_;
  bool loggedIn = h_.account && h_.account->loggedIn;
  if (!loggedIn) {
    note(tx("클라우드 저장과 실시간 멀티 협업을 사용하려면 먼저 RenNode 계정에 로그인해 주세요."),
         theme::paper2, theme::ink2, theme::rule);
    RectF b = take(36);
    button(b, tx("로그인 창 열기"), Btn::Primary, false, [this] {
      close();
      if (onOpenAccount) onOpenAccount();
    }, Glyph::User, true);
    gap(12);
    return;
  }

  // 1. Plan & Storage summary card
  {
    RectF card = take(68);
    g.fillRound(card, theme::radiusInner, theme::paper2);
    g.strokeRound({card.x + 0.5f, card.y + 0.5f, card.w - 1, card.h - 1}, theme::radiusInner, theme::rule);
    g.text(Widen(h_.account->nickname.empty() ? h_.account->username : h_.account->nickname) + L" · " + CloudPlanLabelW(statusInfo_),
           {card.x + 14, card.y + 11, card.w - 120, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);

    std::wstring wsLbl = wsConnected_ ? tx("실시간 연결됨") : tx("연결 대기 중");
    uint32_t wsCol = wsConnected_ ? 0xFF68B684 : theme::muted;
    g.fillRound({card.right() - 102, card.y + 17, 7, 7}, 3.5f, wsCol);
    g.text(wsLbl, {card.right() - 92, card.y + 11, 80, 18}, {11.5f, DWRITE_FONT_WEIGHT_MEDIUM}, wsCol);

    std::wstring usage = statusInfo_.maxStorageBytes > 0
                             ? tx("클라우드 저장 공간: {0} / {1}",
                                  {FormatBytesW(statusInfo_.usedStorageBytes), FormatBytesW(statusInfo_.maxStorageBytes)})
                             : tx("초대받은 팀 프로젝트에서 무료로 공동 작업 가능 · 직접 생성/초대 시 Cloud 플랜 필요");
    g.text(usage, {card.x + 14, card.y + 37, card.w - 28, 18}, {12.0f}, theme::muted);
    gap(12);
  }

  if (!feedback_.empty()) {
    note(feedback_, feedbackError_ ? 0x22E06C75 : 0x2268B684, feedbackError_ ? theme::rose : theme::accent);
  }

  // 2. Current open project sync & local save On/Off
  if (h_.doc && h_.doc->isOpen()) {
    if (!hasActiveLink_) {
      RectF box = take(84);
      g.fillRound(box, theme::radiusInner, theme::paper2);
      g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, theme::rule);
      g.text(tx("현재 프로젝트: {0} (로컬 전용)", {Widen(h_.doc->json()["name"].str())}),
             {box.x + 14, box.y + 10, box.w - 28, 20}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
      bool canHost = statusInfo_.canHostCloud || h_.account->canHostCloud();
      RectF b{box.x + 14, box.y + 38, box.w - 28, 34};
      button(b,
             canHost ? tx("현재 프로젝트를 클라우드에 올리기 (팀 협업 시작)")
                     : tx("클라우드 업로드 (Cloud Basic / Team 플랜 필요)"),
             canHost ? Btn::Primary : Btn::Ghost, canHost,
             [this, canHost] {
               if (!canHost) {
                 feedback_ = tx("방장으로 클라우드 프로젝트를 만들려면 Cloud Basic 또는 Cloud Team 플랜이 필요합니다.");
                 feedbackError_ = true;
                 return;
               }
               close();
               if (onUploadCurrentProject) onUploadCurrentProject();
             },
             Glyph::Upload, true, 13.0f);
      gap(12);
    } else {
      RectF box = take(112);
      g.fillRound(box, theme::radiusInner, theme::paper2);
      g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, theme::accent);

      std::wstring roleW = (activeLink_.role == "owner") ? tx("방장") : tx("팀원");
      int onlineN = 1 + static_cast<int>(remotePeers_.size());
      g.text(tx("클라우드 동기화 중 · {0} · 리비전 #{1} · 동시 접속 {2}명",
                {roleW, std::to_wstring(activeLink_.lastRevision), std::to_wstring(onlineN)}),
             {box.x + 14, box.y + 10, box.w - 28, 20}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent);

      // Local save On/Off toggle
      checkbox({box.x + 14, box.y + 36, box.w - 28, 28},
               tx("로컬 저장 동시 사용 (끄면 클라우드에만 저장)"),
               activeLink_.localSaveEnabled,
               [this](bool v) {
                 activeLink_.localSaveEnabled = v;
                 if (onToggleLocalSave) onToggleLocalSave(v);
               });

      RectF row{box.x + 14, box.y + 70, box.w - 28, 30};
      auto cols = split(row, 2, 8);
      button(cols[0], tx("지금 클라우드 동기화"), Btn::Ghost, false, [this] {
        if (onSyncNow) onSyncNow();
      }, Glyph::RotateCcw, true, 12.5f);
      button(cols[1], tx("클라우드 연결 해제"), Btn::Ghost, false, [this] {
        if (onUnlinkCurrentProject) onUnlinkCurrentProject();
        refresh();
      }, Glyph::Unlink, true, 12.5f);
      gap(12);

      // 3. Team Invite by ID (owner only)
      bool isOwner = (activeLink_.role == "owner");
      if (isOwner) {
        g.text(tx("팀원 초대 (사용자 아이디 입력)"), take(20), {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
        gap(4);
        RectF invRow = take(kInputH);
        float btnW = 112.0f;
        textInput("clb:invite", {invRow.x, invRow.y, invRow.w - btnW - 8.0f, kInputH}, inviteUsername_,
                  [this](const std::wstring& s) { inviteUsername_ = s; },
                  true, nullptr, tx("초대할 팀원 아이디(예: user02)"));
        button({invRow.right() - btnW, invRow.y, btnW, kInputH}, tx("초대 보내기"), Btn::Primary, false,
               [this] { sendInvite(); }, Glyph::Bell, true, 12.5f);
        gap(6);
        g.text(tx("초대받은 사용자의 상단 알림 아이콘에 즉시 알림이 뜨며, 무료 플랜이라도 수락 시 함께 편집할 수 있습니다."),
               take(18), {11.5f}, theme::muted);
        gap(10);
      }

      // 4. Members & Pending Invites
      if (detail_.ok && (!detail_.members.empty() || !detail_.pendingInvitations.empty())) {
        g.text(tx("참여 팀원 ({0}/{1}명)", {std::to_wstring(detail_.members.size()), std::to_wstring(detail_.project.maxMembers)}),
               take(20), {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
        gap(4);
        for (const CloudMemberInfo& m : detail_.members) {
          RectF mr = take(36);
          g.fillRound(mr, 6, theme::paper2);
          uint32_t dotCol = m.online ? 0xFF68B684 : theme::ruleStrong;
          g.fillRound({mr.x + 12, mr.y + 14, 8, 8}, 4, dotCol);
          std::wstring lbl = (m.nickname.empty() ? Widen(m.username) : Widen(m.nickname) + L" (" + Widen(m.username) + L")") + L"  ·  " + (m.role == "owner" ? tx("방장") : tx("팀원")) +
                             (m.online ? (L" (" + tx("접속 중") + L")") : L"");
          g.text(lbl, {mr.x + 28, mr.y, mr.w - 110, mr.h}, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
          bool canKick = isOwner && m.role != "owner";
          bool canLeave = !isOwner && h_.account && m.userId == h_.account->userId;
          if (canKick || canLeave) {
            int64_t uid = m.userId;
            button({mr.right() - 78, mr.y + 4, 70, 28}, canLeave ? tx("나가기") : tx("내보내기"), Btn::Ghost, false,
                   [this, uid, canLeave] { removeMember(uid, canLeave); }, Glyph::Trash, false, 11.5f);
          }
          gap(4);
        }
        for (const CloudInvitationInfo& inv : detail_.pendingInvitations) {
          RectF ir = take(34);
          g.fillRound(ir, 6, theme::paper2);
          g.text((inv.inviteeNickname.empty() ? Widen(inv.inviteeUsername) : Widen(inv.inviteeNickname) + L" (" + Widen(inv.inviteeUsername) + L")") + L"  ·  " + tx("초대 수락 대기 중"),
                 {ir.x + 12, ir.y, ir.w - 96, ir.h}, {12.0f}, theme::muted);
          int64_t iid = inv.id;
          button({ir.right() - 78, ir.y + 3, 70, 28}, tx("취소"), Btn::Ghost, false,
                 [this, iid] { revokeInvite(iid); }, Glyph::Close, false, 11.5f);
          gap(4);
        }
        gap(8);
      }
    }
  }

  // 5. All Cloud Projects (owned + invited)
  g.text(tx("내 클라우드 · 초대받은 프로젝트 ({0})", {std::to_wstring(statusInfo_.projects.size())}),
         take(20), {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  gap(6);
  if (statusInfo_.projects.empty()) {
    note(tx("아직 클라우드 프로젝트가 없습니다. 프로젝트를 올리거나 팀원의 초대를 수락해 시작하세요."),
         theme::paper2, theme::muted, theme::rule);
    return;
  }
  for (const CloudProjectInfo& cp : statusInfo_.projects) {
    RectF pr = take(52);
    bool isCurrent = hasActiveLink_ && activeLink_.cloudProjectId == cp.id;
    g.fillRound(pr, theme::radiusInner, theme::paper2);
    g.strokeRound({pr.x + 0.5f, pr.y + 0.5f, pr.w - 1, pr.h - 1}, theme::radiusInner, isCurrent ? theme::accent : theme::rule);
    g.text(Widen(cp.name), {pr.x + 12, pr.y + 7, pr.w - 104, 20}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(tx("방장: {0} · 멤버 {1}명 · 접속 {2}명",
              {Widen(cp.ownerNickname.empty() ? cp.ownerUsername : cp.ownerNickname), std::to_wstring(cp.memberCount), std::to_wstring(cp.onlineCount)}),
           {pr.x + 12, pr.y + 27, pr.w - 104, 18}, {11.5f}, theme::muted);
    if (!isCurrent) {
      std::string pid = cp.id;
      std::string role = cp.role;
      button({pr.right() - 76, pr.y + 10, 66, 32}, tx("열기"), Btn::Primary, false, [this, pid, role] {
        close();
        if (onOpenCloudProject) onOpenCloudProject(pid, role);
      }, Glyph::FolderOpen, false, 12.5f);
    } else {
      g.text(tx("열림"), {pr.right() - 76, pr.y, 66, pr.h}, {12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent, TextAlign::Center);
    }
    gap(6);
  }
}

// ---------------------------------------------------------------------------------------------------
// Team panel

std::wstring DescribeCollabLocation(const Json& project, const std::string& tab, const std::string& scriptId,
                                    const std::string& guiPresetId, const std::string& guiScreen) {
  if (tab == "assets") return tx("에셋 관리");
  if (tab == "settings") return tx("변수 및 설정");
  if (tab == "gui") {
    std::wstring out = tx("GUI 프리셋");
    for (const Json& u : project["uiPresets"].items())
      if (u["id"].str() == guiPresetId && !u["name"].str().empty()) out += L" · " + Widen(u["name"].str());
    for (const ScreenTab& t : ScreenTabs(project))
      if (t.id == guiScreen) out += L" · " + t.label;
    return out;
  }
  std::wstring out = tx("노드 에디터");
  for (const Json& sc : project["scripts"].items())
    if (sc["id"].str() == scriptId && !sc["title"].str().empty()) out += L" · " + Widen(sc["title"].str());
  return out;
}

void TeamDialog::paintBody() {
  Gfx& g = *gfx_;
  if (peers_.empty()) {
    note(tx("지금 접속한 팀원이 없습니다. 팀원이 같은 클라우드 프로젝트를 열면 여기에 바로 표시됩니다."), theme::paper2, theme::muted, theme::rule);
    RectF b = take(34);
    button(b, tx("팀원 초대 및 클라우드 설정"), Btn::Ghost, false, [this] {
      close();
      if (onOpenCollab) onOpenCollab();
    }, Glyph::Plus, true, 12.5f);
    gap(8);
    return;
  }
  static const Json kEmpty = Json::Object();
  const Json& project = (h_.doc && h_.doc->isOpen()) ? h_.doc->json() : kEmpty;
  for (const RemotePeer& p : peers_) {
    RectF r = take(64);
    g.fillRound(r, theme::radiusInner, theme::paper2);
    g.strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, theme::rule);

    std::wstring name = Widen(p.displayName());
    uint32_t col = ParsePeerColorArgb(p.color, 0xFF);
    RectF av{r.x + 12, r.y + 14, 36, 36};
    g.fillRound(av, 18, col);
    g.text(name.substr(0, 1), av, {15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, 0xFFFFFFFF, TextAlign::Center);

    std::wstring summon = tx("호출"), go = tx("이동");
    TextStyle bst{12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
    float wS = g.measure(summon, bst) + 40, wG = g.measure(go, bst) + 40;
    RectF bS{r.right() - 12 - wS, r.y + 16, wS, 32};
    RectF bG{bS.x - 8 - wG, r.y + 16, wG, 32};
    RemotePeer peer = p;
    button(bG, go, Btn::Primary, false, [this, peer] {
      close();
      if (onGoTo) onGoTo(peer);
    }, Glyph::CornerUpRight, true, 12.5f);
    button(bS, summon, Btn::Ghost, false, [this, peer] {
      if (onSummon) onSummon(peer);
    }, Glyph::Bell, true, 12.5f);

    float textX = av.right() + 12, textW = bG.x - 10 - textX;
    g.text(name, {textX, r.y + 11, textW, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    std::wstring where = DescribeCollabLocation(project, p.tab, p.scriptId, p.guiPresetId, p.guiScreen);
    g.text(where, {textX, r.y + 33, textW, 18}, {12.0f}, theme::muted);
    gap(8);
  }
  gap(4);
}
