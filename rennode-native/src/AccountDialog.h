#pragma once
#include <functional>
#include <string>

#include "Account.h"
#include "Dialogs.h"

// Native modal dialog for RenNode Studio account login, registration (Brevo email code),
// Find ID, Reset Password (email code -> temporary password), password change, and License view.
class AccountDialog : public ModalDialog {
 public:
  AccountDialog() { prefix_ = "acc:"; }
  void show() override;
  bool key(UINT vk) override;
  std::function<void()> onAccountChanged;

 private:
  enum class View { Login, Register, FindId, ResetPw, Account };

  float panelWidth() const override { return 480; }
  std::wstring title() const override;
  std::wstring subtitle() const override;
  Glyph titleGlyph() const override { return Glyph::User; }
  void paintBody() override;

  void setView(View v);
  void fetchCloudSummary();
  void setStatus(const std::wstring& msg, bool isError);
  void runAsync(std::function<AccountApiResult(const std::wstring& baseUrl)> fn,
                std::function<void(const AccountApiResult&)> onDone = nullptr);

  View view_ = View::Login;
  std::wstring status_;
  bool statusError_ = false;

  // Shared form buffers
  std::wstring identifier_;
  std::wstring username_;
  std::wstring email_;
  std::wstring code_;
  std::wstring password_;
  std::wstring password2_;
  std::wstring curPassword_;
  std::wstring newPassword_;
  std::wstring nickname_;
  std::wstring regNickname_;      // signup nickname field
  std::wstring checkedNickname_;  // the nickname that passed the duplicate check (empty = not checked)

  // Cloud subscription usage, loaded in the background each time the account view opens.
  bool cloudLoading_ = false;
  bool cloudLoaded_ = false;
  std::wstring cloudError_;
  int64_t cloudUsedBytes_ = 0;
  int64_t cloudMaxBytes_ = 0;
  int cloudMaxMembers_ = 0;
  int cloudOwnedProjects_ = 0;
  int cloudJoinedProjects_ = 0;
  unsigned cloudFetchGen_ = 0;
};
