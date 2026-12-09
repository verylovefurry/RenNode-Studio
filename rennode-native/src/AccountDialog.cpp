#include "AccountDialog.h"

#include <algorithm>
#include <cctype>

#include "Sdk.h"
#include "Theme.h"
#include "Utf.h"

namespace {
constexpr float kInputH = 34.0f;

std::string TrimNarrow(const std::wstring& w) {
  std::string s = Narrow(w);
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::string LowerAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

void CopyToClipboardW(HWND owner, const std::wstring& text) {
  if (!OpenClipboard(owner)) return;
  EmptyClipboard();
  size_t bytes = (text.size() + 1) * sizeof(wchar_t);
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (mem) {
    void* dst = GlobalLock(mem);
    if (dst) {
      std::memcpy(dst, text.c_str(), bytes);
      GlobalUnlock(mem);
      SetClipboardData(CF_UNICODETEXT, mem);
    } else {
      GlobalFree(mem);
    }
  }
  CloseClipboard();
}

std::wstring PlanDisplayW(const std::string& planCode) {
  if (planCode == "creator") return tx("Creator Edition (영구 라이선스 · 상업 이용 가능)");
  if (planCode == "pro") return tx("Pro (영구 라이선스 · 상업 이용 가능)");
  return tx("Free (비상업 전용 · 타이틀 워터마크 포함)");
}
}  // namespace

std::wstring AccountDialog::title() const {
  switch (view_) {
    case View::Login: return tx("RenNode 계정 로그인");
    case View::Register: return tx("회원가입");
    case View::FindId: return tx("아이디 찾기");
    case View::ResetPw: return tx("비밀번호 찾기");
    case View::Account: return tx("내 계정 및 라이선스");
  }
  return tx("계정");
}

std::wstring AccountDialog::subtitle() const {
  switch (view_) {
    case View::Login: return tx("웹사이트와 동일한 계정으로 로그인해 플랜과 라이선스를 동기화합니다.");
    case View::Register: return tx("이메일 인증번호를 확인한 뒤 새 계정을 만듭니다.");
    case View::FindId: return tx("가입한 이메일로 아이디를 발송합니다.");
    case View::ResetPw: return tx("이메일 인증 후 임시 비밀번호를 발송합니다.");
    case View::Account: return tx("현재 로그인된 계정과 부여된 고유 라이선스 상태입니다.");
  }
  return L"";
}

void AccountDialog::show() {
  status_.clear();
  statusError_ = false;
  password_.clear();
  password2_.clear();
  curPassword_.clear();
  newPassword_.clear();
  nickname_ = (h_.account && h_.account->loggedIn) ? Widen(h_.account->nickname) : L"";
  view_ = (h_.account && h_.account->loggedIn) ? View::Account : View::Login;
  ModalDialog::show();
}

bool AccountDialog::key(UINT vk) {
  if (!open_) return false;
  if (vk == VK_ESCAPE) {
    close();
    return true;
  }
  return ModalDialog::key(vk);
}

void AccountDialog::setView(View v) {
  if (busy_) return;
  view_ = v;
  status_.clear();
  statusError_ = false;
  scroll_ = 0;
  editor_->end();
  if (invalidate_) invalidate_();
}

void AccountDialog::setStatus(const std::wstring& msg, bool isError) {
  status_ = msg;
  statusError_ = isError;
  if (invalidate_) invalidate_();
}

void AccountDialog::runAsync(std::function<AccountApiResult(const std::wstring& baseUrl)> fn,
                             std::function<void(const AccountApiResult&)> onDone) {
  if (busy_ || !h_.paths) return;
  std::wstring baseUrl = ResolveApiBaseUrl(*h_.paths);
  busy_ = true;
  status_.clear();
  statusError_ = false;
  editor_->end();
  if (invalidate_) invalidate_();

  RunInBackground(h_.window, [this, baseUrl, fn = std::move(fn), onDone = std::move(onDone)]() -> std::function<void()> {
    AccountApiResult res = fn(baseUrl);
    return [this, res = std::move(res), onDone = std::move(onDone)] {
      busy_ = false;
      if (res.stateUpdated && h_.account && h_.paths) {
        if (res.state.loggedIn) {
          *h_.account = res.state;
          SaveAccountState(*h_.paths, *h_.account);
        } else {
          ClearAccountState(*h_.paths, *h_.account);
        }
        if (onAccountChanged) onAccountChanged();
      }
      if (!res.message.empty()) {
        status_ = res.message;
        statusError_ = !res.ok;
      }
      if (onDone) onDone(res);
      if (invalidate_) invalidate_();
    };
  });
}

void AccountDialog::paintBody() {
  Gfx& g = *gfx_;

  if (!status_.empty()) {
    uint32_t bg = statusError_ ? 0x26E05252 : 0x2238B27A;
    uint32_t fg = statusError_ ? theme::rose : theme::accent;
    uint32_t bd = statusError_ ? 0x66E05252 : 0x5538B27A;
    note(status_, bg, fg, bd);
    gap(12);
  }

  if (view_ == View::Login || view_ == View::Register) {
    RectF tabRow = take(34);
    gap(14);
    auto cols = split(tabRow, 2, 8);
    button(cols[0], tx("로그인"), view_ == View::Login ? Btn::Primary : Btn::Ghost, !busy_, [this] { setView(View::Login); });
    button(cols[1], tx("회원가입"), view_ == View::Register ? Btn::Primary : Btn::Ghost, !busy_, [this] { setView(View::Register); });
  }

  if (view_ == View::Login) {
    RectF rId = field(tx("아이디 또는 이메일"), kInputH);
    textInput("acc:id", rId, identifier_, [this](const std::wstring& s) { identifier_ = s; }, true, nullptr, L"username or email");

    RectF rPw = field(tx("비밀번호"), kInputH);
    passwordInput("acc:pw", rPw, password_, [this](const std::wstring& s) { password_ = s; }, L"••••••••");

    RectF btnRow = take(38);
    gap(10);
    button(btnRow, busy_ ? tx("로그인 중...") : tx("로그인"), Btn::Primary, !busy_, [this] {
      std::string id = TrimNarrow(identifier_);
      std::string pw = Narrow(password_);
      if (id.empty() || pw.empty()) {
        setStatus(tx("아이디(이메일)와 비밀번호를 모두 입력해 주세요."), true);
        return;
      }
      runAsync(
          [id, pw](const std::wstring& base) { return AccountLogin(base, id, pw); },
          [this](const AccountApiResult& res) {
            if (res.ok) {
              password_.clear();
              view_ = View::Account;
              if (h_.toast) h_.toast(tx("로그인되었습니다."));
            }
          });
    });

    RectF linkRow = take(32);
    auto lcols = split(linkRow, 2, 8);
    button(lcols[0], tx("아이디 찾기"), Btn::Ghost, !busy_, [this] { setView(View::FindId); }, Glyph::File, false, 12.5f);
    button(lcols[1], tx("비밀번호 찾기"), Btn::Ghost, !busy_, [this] { setView(View::ResetPw); }, Glyph::File, false, 12.5f);
    return;
  }

  if (view_ == View::Register) {
    RectF rUser = field(tx("아이디 (영문 소문자·숫자·_·-, 4~24자)"), kInputH);
    textInput("acc:reg_user", rUser, username_, [this](const std::wstring& s) { username_ = s; }, true, nullptr, L"my_id");

    // Email + send code button on one row
    label(take(18), tx("이메일 주소"));
    y_ += 6;
    RectF emailRow = take(kInputH);
    gap();
    float btnW = 128.0f;
    RectF emailBox{emailRow.x, emailRow.y, std::max(100.0f, emailRow.w - btnW - 8.0f), kInputH};
    RectF sendBtn{emailBox.right() + 8.0f, emailRow.y, btnW, kInputH};
    textInput("acc:reg_email", emailBox, email_, [this](const std::wstring& s) { email_ = s; }, true, nullptr, L"you@example.com");
    button(sendBtn, tx("인증번호 발송"), Btn::Apricot, !busy_, [this] {
      std::string em = TrimNarrow(email_);
      if (em.empty()) {
        setStatus(tx("이메일 주소를 먼저 입력해 주세요."), true);
        return;
      }
      runAsync([em](const std::wstring& base) { return AccountSendCode(base, em, "signup"); });
    }, Glyph::File, false, 12.5f);

    RectF rCode = field(tx("이메일 인증번호 (6자리)"), kInputH);
    textInput("acc:reg_code", rCode, code_, [this](const std::wstring& s) { code_ = s; }, true, nullptr, L"123456");

    auto pwCols = fieldRow({tx("비밀번호 (8자 이상)"), tx("비밀번호 확인")}, kInputH);
    passwordInput("acc:reg_pw", pwCols[0], password_, [this](const std::wstring& s) { password_ = s; }, L"••••••••");
    passwordInput("acc:reg_pw2", pwCols[1], password2_, [this](const std::wstring& s) { password2_ = s; }, L"••••••••");

    RectF submitRow = take(38);
    button(submitRow, busy_ ? tx("가입 처리 중...") : tx("가입 완료"), Btn::Primary, !busy_, [this] {
      std::string u = LowerAscii(TrimNarrow(username_));
      std::string em = TrimNarrow(email_);
      std::string cd = TrimNarrow(code_);
      std::string pw = Narrow(password_);
      std::string pw2 = Narrow(password2_);
      if (u.empty() || em.empty() || cd.empty() || pw.empty()) {
        setStatus(tx("모든 항목을 입력해 주세요."), true);
        return;
      }
      if (pw != pw2) {
        setStatus(tx("비밀번호 확인이 일치하지 않습니다."), true);
        return;
      }
      runAsync(
          [u, em, pw, cd](const std::wstring& base) { return AccountRegister(base, u, em, pw, cd); },
          [this](const AccountApiResult& res) {
            if (res.ok) {
              password_.clear();
              password2_.clear();
              code_.clear();
              view_ = View::Account;
              if (h_.toast) h_.toast(tx("회원가입이 완료되었습니다."));
            }
          });
    });
    return;
  }

  if (view_ == View::FindId) {
    RectF rEmail = field(tx("가입한 이메일 주소"), kInputH);
    textInput("acc:find_email", rEmail, email_, [this](const std::wstring& s) { email_ = s; }, true, nullptr, L"you@example.com");

    RectF submitRow = take(38);
    gap(10);
    button(submitRow, busy_ ? tx("발송 중...") : tx("이메일로 아이디 발송"), Btn::Primary, !busy_, [this] {
      std::string em = TrimNarrow(email_);
      if (em.empty()) {
        setStatus(tx("이메일 주소를 입력해 주세요."), true);
        return;
      }
      runAsync([em](const std::wstring& base) { return AccountFindId(base, em); });
    });

    RectF backRow = take(32);
    button(backRow, tx("로그인으로 돌아가기"), Btn::Ghost, !busy_, [this] { setView(View::Login); }, Glyph::File, false, 12.5f);
    return;
  }

  if (view_ == View::ResetPw) {
    RectF rUser = field(tx("아이디"), kInputH);
    textInput("acc:rst_user", rUser, username_, [this](const std::wstring& s) { username_ = s; }, true, nullptr, L"username");

    label(take(18), tx("이메일 주소"));
    y_ += 6;
    RectF emailRow = take(kInputH);
    gap();
    float btnW = 128.0f;
    RectF emailBox{emailRow.x, emailRow.y, std::max(100.0f, emailRow.w - btnW - 8.0f), kInputH};
    RectF sendBtn{emailBox.right() + 8.0f, emailRow.y, btnW, kInputH};
    textInput("acc:rst_email", emailBox, email_, [this](const std::wstring& s) { email_ = s; }, true, nullptr, L"you@example.com");
    button(sendBtn, tx("인증번호 발송"), Btn::Apricot, !busy_, [this] {
      std::string u = LowerAscii(TrimNarrow(username_));
      std::string em = TrimNarrow(email_);
      if (u.empty() || em.empty()) {
        setStatus(tx("아이디와 이메일을 모두 입력해 주세요."), true);
        return;
      }
      runAsync([u, em](const std::wstring& base) { return AccountSendCode(base, em, "reset_password", u); });
    }, Glyph::File, false, 12.5f);

    RectF rCode = field(tx("이메일 인증번호 (6자리)"), kInputH);
    textInput("acc:rst_code", rCode, code_, [this](const std::wstring& s) { code_ = s; }, true, nullptr, L"123456");

    RectF submitRow = take(38);
    gap(10);
    button(submitRow, busy_ ? tx("발송 중...") : tx("임시 비밀번호 발송"), Btn::Primary, !busy_, [this] {
      std::string u = LowerAscii(TrimNarrow(username_));
      std::string em = TrimNarrow(email_);
      std::string cd = TrimNarrow(code_);
      if (u.empty() || em.empty() || cd.empty()) {
        setStatus(tx("아이디, 이메일, 인증번호를 모두 입력해 주세요."), true);
        return;
      }
      runAsync(
          [u, em, cd](const std::wstring& base) { return AccountResetPassword(base, u, em, cd); },
          [this](const AccountApiResult& res) {
            if (res.ok) code_.clear();
          });
    });

    RectF backRow = take(32);
    button(backRow, tx("로그인으로 돌아가기"), Btn::Ghost, !busy_, [this] { setView(View::Login); }, Glyph::File, false, 12.5f);
    return;
  }

  // View::Account
  if (!h_.account || !h_.account->loggedIn) {
    setView(View::Login);
    return;
  }
  const AccountState& acc = *h_.account;

  if (acc.mustChangePassword) {
    note(tx("임시 비밀번호로 로그인했습니다. 보안을 위해 아래에서 새 비밀번호로 변경해 주세요."), 0x26E05252, theme::rose, 0x66E05252);
    gap(12);
  }

  // Profile & Plan summary card
  {
    RectF cardBox = take(144);
    gap(14);
    g.fillRound(cardBox, theme::radiusCard, theme::paper);
    g.strokeRound({cardBox.x + 0.5f, cardBox.y + 0.5f, cardBox.w - 1, cardBox.h - 1}, theme::radiusCard, theme::rule);

    float tx0 = cardBox.x + 14;
    float tw = cardBox.w - 28;
    g.text(tx("아이디"), {tx0, cardBox.y + 12, 86, 20}, {12.5f}, theme::muted);
    g.text(Widen(acc.username), {tx0 + 88, cardBox.y + 12, tw - 88, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true}, theme::ink);

    g.text(tx("닉네임"), {tx0, cardBox.y + 38, 86, 20}, {12.5f}, theme::muted);
    g.text(acc.nickname.empty() ? tx("설정 안 됨") : Widen(acc.nickname), {tx0 + 88, cardBox.y + 38, tw - 88, 20},
           {13.0f, acc.nickname.empty() ? DWRITE_FONT_WEIGHT_NORMAL : DWRITE_FONT_WEIGHT_SEMI_BOLD},
           acc.nickname.empty() ? theme::muted : theme::ink);

    g.text(tx("이메일"), {tx0, cardBox.y + 64, 86, 20}, {12.5f}, theme::muted);
    g.text(Widen(acc.maskedEmail), {tx0 + 88, cardBox.y + 64, tw - 88, 20}, {13.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink2);

    g.text(tx("플랜"), {tx0, cardBox.y + 90, 86, 20}, {12.5f}, theme::muted);
    uint32_t planColor = acc.hasPaidLicense() ? theme::accent : theme::ink;
    g.text(PlanDisplayW(acc.planCode), {tx0 + 88, cardBox.y + 90, tw - 88, 20}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, planColor);

    std::wstring wmText = acc.hasPaidLicense()
                              ? tx("라이선스 서명 검증됨 · 게임 내보내기 시 Free 워터마크 자동 해제")
                              : tx("Free 플랜 · 게임 내보내기 시 타이틀 워터마크 포함");
    g.text(wmText, {tx0, cardBox.y + 116, tw, 18}, {12.0f}, acc.hasPaidLicense() ? theme::accent : theme::muted);
  }

  // Unique License Key box
  {
    RectF licBox = take(68);
    gap(14);
    g.fillRound(licBox, theme::radiusCard, theme::paper);
    g.strokeRound({licBox.x + 0.5f, licBox.y + 0.5f, licBox.w - 1, licBox.h - 1}, theme::radiusCard, theme::rule);
    g.text(tx("고유 라이선스 키"), {licBox.x + 14, licBox.y + 10, licBox.w - 28, 18}, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::muted);
    if (!acc.licenseKey.empty()) {
      RectF copyBtn{licBox.right() - 82, licBox.y + 28, 68, 28};
      g.text(Widen(acc.licenseKey), {licBox.x + 14, licBox.y + 30, licBox.w - 104, 24},
             {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true}, theme::ink);
      button(copyBtn, tx("복사"), Btn::Ghost, true, [this] {
        if (h_.account && !h_.account->licenseKey.empty()) {
          CopyToClipboardW(h_.window, Widen(h_.account->licenseKey));
          if (h_.toast) h_.toast(tx("고유 라이선스 키를 복사했습니다."));
        }
      }, Glyph::Copy, false, 12.0f);
    } else {
      g.text(tx("아직 부여된 유료 라이선스가 없습니다."), {licBox.x + 14, licBox.y + 32, licBox.w - 28, 22}, {12.5f}, theme::muted);
    }
  }

  // Nickname section (unique, up to 20 characters; saving an empty value clears it)
  {
    auto ncols = fieldRow({tx("닉네임 (최대 20자, 중복 불가)")}, kInputH);
    RectF nickBox{ncols[0].x, ncols[0].y, ncols[0].w - 112, ncols[0].h};
    RectF nickBtn{ncols[0].right() - 104, ncols[0].y, 104, ncols[0].h};
    textInput("acc:nickname", nickBox, nickname_, [this](const std::wstring& s) { nickname_ = s.size() > 40 ? s.substr(0, 40) : s; },
              false, nullptr, L"Minong");
    button(nickBtn, tx("닉네임 저장"), Btn::Ghost, !busy_, [this] {
      std::wstring trimmed = nickname_;
      while (!trimmed.empty() && iswspace(trimmed.back())) trimmed.pop_back();
      while (!trimmed.empty() && iswspace(trimmed.front())) trimmed.erase(trimmed.begin());
      size_t codePoints = 0;
      for (wchar_t c : trimmed)
        if (c < 0xDC00 || c > 0xDFFF) ++codePoints;  // a surrogate pair counts as one character, like the server
      if (codePoints > 20) {
        setStatus(tx("닉네임은 최대 20자까지 입력할 수 있습니다."), true);
        return;
      }
      std::string tok = h_.account ? h_.account->token : "";
      std::string nick = Narrow(trimmed);
      runAsync([tok, nick](const std::wstring& base) { return AccountSetNickname(base, tok, nick); },
               [this](const AccountApiResult& res) {
                 if (res.ok && h_.account) nickname_ = Widen(h_.account->nickname);
               });
    }, Glyph::User, false, 12.5f);
    gap(14);
  }

  // Password change section
  {
    auto cols = fieldRow({tx("현재 비밀번호"), tx("새 비밀번호 (8자 이상)")}, kInputH);
    passwordInput("acc:cur_pw", cols[0], curPassword_, [this](const std::wstring& s) { curPassword_ = s; }, L"••••••••");
    passwordInput("acc:new_pw", cols[1], newPassword_, [this](const std::wstring& s) { newPassword_ = s; }, L"••••••••");

    RectF chgRow = take(34);
    gap(14);
    button(chgRow, tx("비밀번호 변경"), Btn::Ghost, !busy_, [this] {
      std::string cp = Narrow(curPassword_);
      std::string np = Narrow(newPassword_);
      if (cp.empty() || np.size() < 8) {
        setStatus(tx("현재 비밀번호와 8자 이상의 새 비밀번호를 입력해 주세요."), true);
        return;
      }
      std::string tok = h_.account ? h_.account->token : "";
      runAsync(
          [tok, cp, np](const std::wstring& base) { return AccountChangePassword(base, tok, cp, np); },
          [this](const AccountApiResult& res) {
            if (res.ok && h_.account && h_.paths) {
              h_.account->mustChangePassword = false;
              SaveAccountState(*h_.paths, *h_.account);
              curPassword_.clear();
              newPassword_.clear();
            }
          });
    });
  }

  // Bottom actions: Refresh license & Logout
  RectF actRow = take(36);
  auto acols = split(actRow, 2, 8);
  button(acols[0], busy_ ? tx("동기화 중...") : tx("플랜·라이선스 새로고침"), Btn::Primary, !busy_, [this] {
    std::string tok = h_.account ? h_.account->token : "";
    runAsync(
        [tok](const std::wstring& base) { return AccountFetchMe(base, tok); },
        [this](const AccountApiResult& res) {
          if (res.ok) {
            setStatus(tx("서버에서 최신 플랜과 라이선스를 동기화했습니다."), false);
          } else if (res.httpStatus == 401 && h_.account && h_.paths) {
            ClearAccountState(*h_.paths, *h_.account);
            if (onAccountChanged) onAccountChanged();
            view_ = View::Login;
            setStatus(tx("세션이 만료되었습니다. 다시 로그인해 주세요."), true);
          }
        });
  }, Glyph::File, false, 12.5f);

  button(acols[1], tx("로그아웃"), Btn::Ghost, !busy_, [this] {
    std::string tok = h_.account ? h_.account->token : "";
    runAsync(
        [tok](const std::wstring& base) { return AccountLogout(base, tok); },
        [this](const AccountApiResult&) {
          view_ = View::Login;
          if (h_.toast) h_.toast(tx("로그아웃되었습니다."));
        });
  }, Glyph::File, false, 12.5f);
}
