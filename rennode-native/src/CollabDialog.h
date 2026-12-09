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

  std::vector<NotificationItem> items_;
  std::wstring status_;
  bool statusError_ = false;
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
