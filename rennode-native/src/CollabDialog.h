#pragma once
#include <functional>
#include <string>
#include <vector>

#include "CollabClient.h"
#include "Dialogs.h"

// Notification center modal: shows real-time team collaboration invitations with Accept / Decline buttons
// (Free-plan invitees can accept and join immediately) and status notifications.
class NotificationDialog : public ModalDialog {
 public:
  NotificationDialog() { prefix_ = "notif:"; }
  void show() override;
  bool key(UINT vk) override;
  void refresh();

  std::function<void(int unreadCount)> onUnreadChanged;
  std::function<void(const std::string& cloudProjectId, const std::string& projectName)> onAcceptedProject;
  std::function<void()> onOpenAccount;

 private:
  float panelWidth() const override { return 520; }
  std::wstring title() const override { return tx("알림 및 협업 초대"); }
  std::wstring subtitle() const override { return tx("받은 팀 협업 초대를 수락하면 무료 플랜에서도 즉시 공동 작업할 수 있습니다."); }
  Glyph titleGlyph() const override { return Glyph::Bell; }
  void paintBody() override;
  void respond(int64_t invitationId, bool accept);
  void markAllRead();
  void runQueuedRefresh();

  bool refreshQueued_ = false;  // asked while a request was running: one more fetch afterwards, not one per ask
  std::vector<NotificationItem> items_;
  std::wstring status_;
  bool statusError_ = false;
};

// First step of the realtime-collab button: choose which project to collaborate on.
// Lists this PC's projects (cloud-linked ones marked) and cloud projects the user joined but has no local copy of.
class CollabProjectPickerDialog : public ModalDialog {
 public:
  struct LocalEntry {
    int index = -1;            // index into MainWindow::projects_
    std::wstring name;
    bool cloudLinked = false;  // already linked to a cloud project (realtime sync)
    bool isCurrent = false;    // the project open in the editor
  };

  CollabProjectPickerDialog() { prefix_ = "cpp:"; }
  void open(std::vector<LocalEntry> locals);
  bool key(UINT vk) override;

  std::function<void(int localIndex)> onPickLocal;
  std::function<void(const std::string& cloudProjectId, const std::string& role)> onPickCloud;

 private:
  float panelWidth() const override { return 540; }
  std::wstring title() const override { return tx("실시간 협업할 프로젝트 선택"); }
  std::wstring subtitle() const override { return tx("선택한 프로젝트를 열고 클라우드 연결·팀원 초대 화면으로 이어집니다."); }
  Glyph titleGlyph() const override { return Glyph::Sparkles; }
  void paintBody() override;
  void fetchCloudProjects();

  std::vector<LocalEntry> locals_;
  std::vector<CloudProjectInfo> cloudOnly_;  // joined cloud projects without a local copy
  bool cloudLoaded_ = false;
  std::wstring cloudError_;
};

// Cloud save & realtime multi-user collaboration dialog:
// - Shows user's Cloud Basic / Cloud Team plan & storage usage
// - Uploads current project to cloud or toggles Local Save On/Off
// - Invites teammates by user ID (username) -> pushes real-time notification to their Bell icon
// - Lists team members, pending invitations, and all owned/joined cloud projects
class CollabDialog : public ModalDialog {
 public:
  CollabDialog() { prefix_ = "clb:"; }
  void show() override;
  bool key(UINT vk) override;
  void refresh();

  void setContext(bool wsConnected, bool hasActiveLink, const CloudLinkInfo& activeLink,
                  const std::vector<RemotePeer>& remotePeers) {
    wsConnected_ = wsConnected;
    hasActiveLink_ = hasActiveLink;
    activeLink_ = activeLink;
    remotePeers_ = remotePeers;
  }

  std::function<void()> onOpenAccount;
  std::function<void()> onUploadCurrentProject;
  std::function<void(bool localSaveEnabled)> onToggleLocalSave;
  std::function<void()> onSyncNow;
  std::function<void()> onUnlinkCurrentProject;
  std::function<void(const std::string& cloudProjectId, const std::string& role)> onOpenCloudProject;

 private:
  float panelWidth() const override { return 580; }
  std::wstring title() const override { return tx("클라우드 및 실시간 협업"); }
  std::wstring subtitle() const override { return tx("팀원을 아이디로 초대하고 하나의 프로젝트를 실시간으로 함께 편집합니다."); }
  Glyph titleGlyph() const override { return Glyph::User; }
  void paintBody() override;
  void sendInvite();
  void revokeInvite(int64_t invId);
  void removeMember(int64_t userId, bool isSelf);

  bool wsConnected_ = false;
  bool hasActiveLink_ = false;
  CloudLinkInfo activeLink_;
  std::vector<RemotePeer> remotePeers_;

  CloudStatusInfo statusInfo_;
  CloudProjectDetail detail_;
  std::wstring inviteUsername_;
  std::wstring feedback_;
  bool feedbackError_ = false;
};

// Where a teammate is in the editor, e.g. "노드 에디터 · 1장" or "GUI 프리셋 · 기본 · 타이틀".
// tab: "graph" | "assets" | "gui" | "settings" (as sent in presence).
std::wstring DescribeCollabLocation(const Json& project, const std::string& tab, const std::string& scriptId,
                                    const std::string& guiPresetId, const std::string& guiScreen);

// Team panel: who is online in this cloud project and where each person is. "이동" jumps to that
// teammate's location; "호출" asks them (corner prompt on their side) to come to mine.
class TeamDialog : public ModalDialog {
 public:
  TeamDialog() { prefix_ = "team:"; }
  void setPeers(const std::vector<RemotePeer>& peers) { peers_ = peers; }
  std::function<void(const RemotePeer&)> onGoTo;
  std::function<void(const RemotePeer&)> onSummon;
  std::function<void()> onOpenCollab;  // members, invites and cloud settings

 private:
  float panelWidth() const override { return 500; }
  std::wstring title() const override { return tx("팀원"); }
  std::wstring subtitle() const override { return tx("지금 이 프로젝트에 접속한 팀원과 각자 보고 있는 화면입니다."); }
  Glyph titleGlyph() const override { return Glyph::User; }
  void paintBody() override;

  std::vector<RemotePeer> peers_;
};
