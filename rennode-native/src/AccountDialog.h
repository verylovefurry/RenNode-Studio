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
};
