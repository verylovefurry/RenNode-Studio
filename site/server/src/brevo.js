function escapeHtml(str) {
  return String(str)
    .replaceAll('&', '&amp;')
    .replaceAll('<', '&lt;')
    .replaceAll('>', '&gt;')
    .replaceAll('"', '&quot;')
    .replaceAll("'", '&#39;');
}

function renderEmailShell({ title, intro, highlightLabel, highlightValue, footer }) {
  const safeTitle = escapeHtml(title);
  const safeIntro = escapeHtml(intro);
  const safeLabel = escapeHtml(highlightLabel);
  const safeValue = escapeHtml(highlightValue);
  const safeFooter = escapeHtml(footer);

  return `<!doctype html>
<html lang="ko">
<head><meta charset="utf-8"><title>${safeTitle}</title></head>
<body style="margin:0;padding:24px;background:#f5f3ef;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,'Noto Sans KR',sans-serif;color:#141311;">
  <div style="max-width:520px;margin:0 auto;background:#ffffff;border:1px solid #d9d4cb;padding:32px;">
    <div style="font-size:13px;letter-spacing:0.08em;text-transform:uppercase;color:#6b665e;margin-bottom:8px;">RenNode Studio</div>
    <h1 style="margin:0 0 16px;font-size:20px;line-height:1.35;color:#141311;">${safeTitle}</h1>
    <p style="margin:0 0 20px;font-size:14px;line-height:1.65;color:#3d3a35;">${safeIntro}</p>
    <div style="background:#f5f3ef;border:1px solid #d9d4cb;padding:18px 20px;margin:0 0 20px;">
      <div style="font-size:12px;color:#6b665e;margin-bottom:6px;">${safeLabel}</div>
      <div style="font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:22px;font-weight:600;letter-spacing:0.08em;color:#141311;word-break:break-all;">${safeValue}</div>
    </div>
    <p style="margin:0;font-size:12px;line-height:1.6;color:#6b665e;">${safeFooter}</p>
  </div>
</body>
</html>`;
}

export function createBrevoMailer(brevoCfg) {
  async function send({ toEmail, toName, subject, htmlContent, textContent }) {
    if (!brevoCfg.apiKey || !brevoCfg.senderEmail) {
      throw new Error('BREVO_NOT_CONFIGURED');
    }

    const res = await fetch('https://api.brevo.com/v3/smtp/email', {
      method: 'POST',
      headers: {
        'api-key': brevoCfg.apiKey,
        'content-type': 'application/json',
        accept: 'application/json',
      },
      body: JSON.stringify({
        sender: {
          name: brevoCfg.senderName || 'RenNode Studio',
          email: brevoCfg.senderEmail,
        },
        to: [{ email: toEmail, name: toName || toEmail }],
        subject,
        htmlContent,
        textContent,
      }),
      signal: AbortSignal.timeout(12_000),
    });

    if (!res.ok) {
      const bodyText = await res.text().catch(() => '');
      const err = new Error(`Brevo API error (${res.status}): ${bodyText.slice(0, 200)}`);
      err.status = res.status;
      throw err;
    }

    return res.json().catch(() => ({ ok: true }));
  }

  return {
    isConfigured: Boolean(brevoCfg.apiKey && brevoCfg.senderEmail),

    async sendVerificationCode({ toEmail, code, purpose }) {
      const isReset = purpose === 'reset_password';
      const subject = isReset
        ? '[RenNode Studio] 비밀번호 재설정 인증번호'
        : '[RenNode Studio] 회원가입 이메일 인증번호';
      const title = isReset ? '비밀번호 재설정 인증번호' : '이메일 인증번호 안내';
      const intro = isReset
        ? 'RenNode Studio 비밀번호 찾기를 요청하셨습니다. 아래 6자리 인증번호를 10분 이내에 입력해 주세요.'
        : 'RenNode Studio 회원가입을 진행해 주셔서 감사합니다. 아래 6자리 인증번호를 10분 이내에 입력해 주세요.';
      const footer = '본인이 요청하지 않은 경우 이 메일을 무시해 주세요. 인증번호는 10분 후 자동 만료됩니다.';

      return send({
        toEmail,
        subject,
        htmlContent: renderEmailShell({
          title,
          intro,
          highlightLabel: '인증번호 (10분 유효)',
          highlightValue: code,
          footer,
        }),
        textContent: `${title}\n\n${intro}\n\n인증번호: ${code}\n\n${footer}`,
      });
    },

    async sendFindId({ toEmail, username }) {
      const subject = '[RenNode Studio] 요청하신 아이디 안내';
      const title = '가입된 아이디 안내';
      const intro = '요청하신 이메일 주소로 등록된 RenNode Studio 계정 아이디입니다.';
      const footer = '본인이 요청하지 않은 경우 계정 보안을 위해 비밀번호를 점검해 주세요.';

      return send({
        toEmail,
        toName: username,
        subject,
        htmlContent: renderEmailShell({
          title,
          intro,
          highlightLabel: '회원 아이디',
          highlightValue: username,
          footer,
        }),
        textContent: `${title}\n\n${intro}\n\n아이디: ${username}\n\n${footer}`,
      });
    },

    async sendTempPassword({ toEmail, username, tempPassword }) {
      const subject = '[RenNode Studio] 임시 비밀번호 발급 안내';
      const title = '임시 비밀번호가 발급되었습니다';
      const intro = `${username} 계정의 비밀번호가 임시 비밀번호로 초기화되었습니다. 보안을 위해 기존 로그인 세션은 모두 로그아웃되었으며, 로그인 후 반드시 새 비밀번호로 변경해 주세요.`;
      const footer = '본인이 요청하지 않은 경우 즉시 로그인하여 비밀번호를 변경해 주세요.';

      return send({
        toEmail,
        toName: username,
        subject,
        htmlContent: renderEmailShell({
          title,
          intro,
          highlightLabel: '임시 비밀번호',
          highlightValue: tempPassword,
          footer,
        }),
        textContent: `${title}\n\n${intro}\n\n임시 비밀번호: ${tempPassword}\n\n${footer}`,
      });
    },

    async sendPlanGranted({ toEmail, username, planCode, licenseKey }) {
      const planLabel = planCode === 'creator' ? 'Creator Edition' : 'Pro';
      const subject = `[RenNode Studio] ${planLabel} 라이선스가 부여되었습니다`;
      const title = `${planLabel} 영구 라이선스 발급 완료`;
      const intro = `${username} 계정에 RenNode Studio ${planLabel} 플랜과 고유 라이선스 키가 부여되었습니다. 웹사이트 또는 데스크톱 앱에서 로그인하면 즉시 적용됩니다.`;
      const footer = '고유 라이선스 키는 타인과 공유하지 마세요. 앱 재실행 또는 계정 새로고침 시 플랜이 자동 동기화됩니다.';

      return send({
        toEmail,
        toName: username,
        subject,
        htmlContent: renderEmailShell({
          title,
          intro,
          highlightLabel: `${planLabel} 고유 라이선스 키`,
          highlightValue: licenseKey,
          footer,
        }),
        textContent: `${title}\n\n${intro}\n\n고유 라이선스 키: ${licenseKey}\n\n${footer}`,
      });
    },
  };
}
