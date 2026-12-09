import express from 'express';
import rateLimit from 'express-rate-limit';
import { z } from 'zod';
import {
  generateSessionToken,
  generateTempPassword,
  generateVerificationCode,
  hashPassword,
  hmacSha256Hex,
  safeEqualString,
  sha256Hex,
  verifyPassword,
} from '../crypto.js';
import { writeAudit } from '../db.js';
import { buildUserProfile, getUserActiveLicense, resolveEffectiveRole } from '../licenseService.js';
import { clearSessionCookie, createRequireAuth, extractAuthToken, getClientIp, noStore, setSessionCookie } from '../middleware.js';

const USERNAME_RE = /^[a-z0-9][a-z0-9_-]{2,22}[a-z0-9]$/;
const CODE_RE = /^\d{6}$/;

const SendCodeSchema = z.object({
  email: z.string().trim().email('올바른 이메일 주소를 입력해 주세요.').max(254),
  purpose: z.enum(['signup', 'reset_password']),
  username: z.string().trim().max(32).optional(),
});

const RegisterSchema = z.object({
  username: z
    .string()
    .trim()
    .toLowerCase()
    .regex(USERNAME_RE, '아이디는 영문 소문자·숫자·밑줄(_)·하이픈(-) 4~24자여야 합니다.'),
  email: z.string().trim().toLowerCase().email('올바른 이메일 주소를 입력해 주세요.').max(254),
  password: z.string().min(8, '비밀번호는 8자 이상이어야 합니다.').max(128, '비밀번호는 128자 이하여야 합니다.'),
  code: z.string().trim().regex(CODE_RE, '6자리 인증번호를 입력해 주세요.'),
  clientType: z.enum(['web', 'app']).default('web'),
  deviceName: z.string().trim().max(80).optional(),
});

const LoginSchema = z.object({
  identifier: z.string().trim().min(1, '아이디 또는 이메일을 입력해 주세요.').max(254),
  password: z.string().min(1, '비밀번호를 입력해 주세요.').max(128),
  clientType: z.enum(['web', 'app']).default('web'),
  deviceName: z.string().trim().max(80).optional(),
});

const FindIdSchema = z.object({
  email: z.string().trim().toLowerCase().email('올바른 이메일 주소를 입력해 주세요.').max(254),
});

const ResetPasswordSchema = z.object({
  username: z.string().trim().toLowerCase().min(1, '아이디를 입력해 주세요.').max(32),
  email: z.string().trim().toLowerCase().email('올바른 이메일 주소를 입력해 주세요.').max(254),
  code: z.string().trim().regex(CODE_RE, '6자리 인증번호를 입력해 주세요.'),
});

// Display nickname: 1-20 characters (code points), no control/format characters, no surrounding spaces.
const NicknameValue = z
  .string()
  .transform((v) => v.trim().replace(/\s+/g, ' '))
  .refine((v) => [...v].length <= 20, '닉네임은 최대 20자까지 입력할 수 있습니다.')
  .refine((v) => !/[\p{C}]/u.test(v), '닉네임에 사용할 수 없는 문자가 포함되어 있습니다.');
const RequiredNickname = NicknameValue.refine((v) => v.length > 0, '닉네임을 입력해 주세요.');

const NicknameSchema = z.object({ nickname: NicknameValue });
const NicknameCheckSchema = z.object({ nickname: RequiredNickname });
// Signup nickname: required by current clients; v1.1.2 and older apps send none and set it later.
const RegisterWithNicknameSchema = RegisterSchema.extend({ nickname: RequiredNickname.optional() });

const ChangePasswordSchema = z.object({
  currentPassword: z.string().min(1, '현재 비밀번호를 입력해 주세요.').max(128),
  newPassword: z.string().min(8, '새 비밀번호는 8자 이상이어야 합니다.').max(128, '새 비밀번호는 128자 이하여야 합니다.'),
});

function parseBody(schema, body, res) {
  const parsed = schema.safeParse(body);
  if (!parsed.success) {
    const first = parsed.error.issues[0];
    res.status(400).json({ error: first?.message || '입력값이 올바르지 않습니다.', code: 'VALIDATION_ERROR' });
    return null;
  }
  return parsed.data;
}

export function createAuthRouter({ pool, cfg, mailer, disableRateLimit = false, collabHub = null }) {
  const router = express.Router();
  router.use(noStore);

  const requireAuth = createRequireAuth(pool, cfg);

  const emailLimiter = disableRateLimit
    ? (_req, _res, next) => next()
    : rateLimit({
        windowMs: 15 * 60 * 1000,
        max: 12,
        standardHeaders: true,
        legacyHeaders: false,
        message: { error: '이메일 요청이 너무 많습니다. 잠시 후 다시 시도해 주세요.', code: 'RATE_LIMITED' },
      });

  const loginLimiter = disableRateLimit
    ? (_req, _res, next) => next()
    : rateLimit({
        windowMs: 15 * 60 * 1000,
        max: 20,
        standardHeaders: true,
        legacyHeaders: false,
        message: { error: '로그인 시도가 너무 많습니다. 15분 후 다시 시도해 주세요.', code: 'RATE_LIMITED' },
      });

  async function verifyAndConsumeCode(email, purpose, code) {
    const res = await pool.query(
      `SELECT id, code_hash, attempts, expires_at
         FROM email_verifications
        WHERE LOWER(email) = LOWER($1)
          AND purpose = $2
          AND consumed_at IS NULL
          AND expires_at > NOW()
        ORDER BY created_at DESC, id DESC
        LIMIT 1`,
      [email, purpose],
    );
    const row = res.rows[0];
    if (!row) return { ok: false, error: '유효한 인증번호가 없거나 만료되었습니다. 인증번호를 다시 요청해 주세요.' };
    if (row.attempts >= 5) {
      await pool.query('UPDATE email_verifications SET consumed_at = NOW() WHERE id = $1', [row.id]);
      return { ok: false, error: '인증번호 입력 실패 횟수를 초과했습니다. 새 인증번호를 발급받아 주세요.' };
    }

    const expectedHash = hmacSha256Hex(cfg.codeHmacSecret, `${purpose}:${email.toLowerCase()}:${code}`);
    if (!safeEqualString(expectedHash, row.code_hash)) {
      await pool.query('UPDATE email_verifications SET attempts = attempts + 1 WHERE id = $1', [row.id]);
      return { ok: false, error: '인증번호가 일치하지 않습니다.' };
    }

    await pool.query('UPDATE email_verifications SET consumed_at = NOW() WHERE id = $1', [row.id]);
    return { ok: true };
  }

  async function createSessionForUser(user, { clientType, deviceName, req }) {
    const rawToken = generateSessionToken();
    const tokenHash = sha256Hex(rawToken);
    const ttlMs = clientType === 'app' ? cfg.sessionTtlAppMs : cfg.sessionTtlWebMs;
    const expiresAt = new Date(Date.now() + ttlMs);

    await pool.query(
      `INSERT INTO sessions (user_id, token_hash, client_type, device_name, ip_address, user_agent, expires_at)
       VALUES ($1, $2, $3, $4, $5, $6, $7)`,
      [
        user.id,
        tokenHash,
        clientType,
        deviceName || null,
        getClientIp(req),
        String(req.get('user-agent') || '').slice(0, 200),
        expiresAt,
      ],
    );

    return { rawToken, expiresAt };
  }

  // A nickname is taken when another account holds it (case-insensitively) or it is the operator's reserved one.
  async function isNicknameTaken(nickname, exceptUserId = null) {
    if (cfg.ownerNickname && nickname.toLowerCase() === cfg.ownerNickname.toLowerCase()) {
      const owner = exceptUserId ? await pool.query('SELECT username FROM users WHERE id = $1', [exceptUserId]) : { rows: [] };
      if ((owner.rows[0]?.username || '').toLowerCase() !== (cfg.ownerUsername || '').toLowerCase()) return true;
    }
    const res = await pool.query('SELECT id FROM users WHERE LOWER(nickname) = LOWER($1) LIMIT 1', [nickname]);
    return res.rows.length > 0 && Number(res.rows[0].id) !== Number(exceptUserId);
  }

  // 0. 닉네임 중복 확인 (회원가입 전에도 사용)
  router.post('/nickname/check', loginLimiter, async (req, res, next) => {
    try {
      const data = parseBody(NicknameCheckSchema, req.body, res);
      if (!data) return;
      const taken = await isNicknameTaken(data.nickname);
      return res.json({
        ok: true,
        nickname: data.nickname,
        available: !taken,
        message: taken ? '이미 사용 중인 닉네임입니다.' : '사용할 수 있는 닉네임입니다.',
      });
    } catch (err) {
      return next(err);
    }
  });

  // 1. 이메일 인증번호 발송 (회원가입 / 비밀번호 찾기)
  router.post('/send-code', emailLimiter, async (req, res, next) => {
    try {
      const data = parseBody(SendCodeSchema, req.body, res);
      if (!data) return;

      const email = data.email.toLowerCase();
      const ip = getClientIp(req);

      // 60초 재발송 쿨다운 검사
      const recent = await pool.query(
        `SELECT created_at FROM email_verifications
          WHERE LOWER(email) = LOWER($1) AND purpose = $2 AND created_at > NOW() - INTERVAL '60 seconds'
          ORDER BY created_at DESC LIMIT 1`,
        [email, data.purpose],
      );
      if (recent.rows.length > 0) {
        return res.status(429).json({ error: '인증번호는 60초마다 다시 발송할 수 있습니다.', code: 'COOLDOWN' });
      }

      if (data.purpose === 'signup') {
        const dup = await pool.query('SELECT id FROM users WHERE LOWER(email) = LOWER($1) LIMIT 1', [email]);
        if (dup.rows.length > 0) {
          return res.status(409).json({ error: '이미 가입된 이메일 주소입니다.', code: 'EMAIL_EXISTS' });
        }
      } else if (data.purpose === 'reset_password') {
        const username = (data.username || '').trim().toLowerCase();
        if (!username) {
          return res.status(400).json({ error: '아이디를 함께 입력해 주세요.', code: 'VALIDATION_ERROR' });
        }
        const match = await pool.query(
          'SELECT id FROM users WHERE LOWER(username) = LOWER($1) AND LOWER(email) = LOWER($2) LIMIT 1',
          [username, email],
        );
        if (match.rows.length === 0) {
          // 계정 존재 여부 열거 방지를 위해 동일한 성공 안내 반환
          return res.json({ ok: true, message: '입력하신 정보와 일치하는 계정이 있다면 인증번호를 이메일로 발송했습니다.' });
        }
      }

      const code = generateVerificationCode();
      const codeHash = hmacSha256Hex(cfg.codeHmacSecret, `${data.purpose}:${email}:${code}`);
      const expiresAt = new Date(Date.now() + cfg.verificationCodeTtlMs);

      await pool.query(
        `UPDATE email_verifications SET consumed_at = NOW()
          WHERE LOWER(email) = LOWER($1) AND purpose = $2 AND consumed_at IS NULL`,
        [email, data.purpose],
      );
      await pool.query(
        `INSERT INTO email_verifications (email, purpose, code_hash, expires_at, ip_address)
         VALUES ($1, $2, $3, $4, $5)`,
        [email, data.purpose, codeHash, expiresAt, ip],
      );

      await mailer.sendVerificationCode({ toEmail: email, code, purpose: data.purpose });
      await writeAudit(pool, { event: 'email_code_sent', ip, detail: { purpose: data.purpose } });

      return res.json({
        ok: true,
        message: '인증번호를 이메일로 발송했습니다. 10분 이내에 입력해 주세요.',
      });
    } catch (err) {
      if (err?.message === 'BREVO_NOT_CONFIGURED') {
        return res.status(503).json({ error: '이메일 발송 서비스가 아직 설정되지 않았습니다.', code: 'MAIL_NOT_CONFIGURED' });
      }
      return next(err);
    }
  });

  // 2. 회원가입 (인증번호 검증 후 계정 생성 + 로그인)
  router.post('/register', loginLimiter, async (req, res, next) => {
    try {
      const data = parseBody(RegisterWithNicknameSchema, req.body, res);
      if (!data) return;

      const ip = getClientIp(req);
      const dupUser = await pool.query('SELECT id FROM users WHERE LOWER(username) = LOWER($1) LIMIT 1', [data.username]);
      if (dupUser.rows.length > 0) {
        return res.status(409).json({ error: '이미 사용 중인 아이디입니다.', code: 'USERNAME_EXISTS' });
      }
      const dupEmail = await pool.query('SELECT id FROM users WHERE LOWER(email) = LOWER($1) LIMIT 1', [data.email]);
      if (dupEmail.rows.length > 0) {
        return res.status(409).json({ error: '이미 가입된 이메일 주소입니다.', code: 'EMAIL_EXISTS' });
      }
      const nickname = data.nickname || null;
      if (nickname && (await isNicknameTaken(nickname))) {
        return res.status(409).json({ error: '이미 사용 중인 닉네임입니다.', code: 'NICKNAME_EXISTS' });
      }

      const verified = await verifyAndConsumeCode(data.email, 'signup', data.code);
      if (!verified.ok) {
        return res.status(400).json({ error: verified.error, code: 'INVALID_CODE' });
      }

      const passwordHash = await hashPassword(data.password);
      const role = resolveEffectiveRole({ email: data.email, role: 'user' }, cfg);

      const ins = await pool.query(
        `INSERT INTO users (username, email, password_hash, email_verified, role, plan_code, last_login_at, nickname)
         VALUES ($1, $2, $3, TRUE, $4, 'free', NOW(), $5)
         RETURNING id, username, email, role, plan_code, cloud_addon, plan_purchased_at, must_change_password, created_at, nickname`,
        [data.username, data.email, passwordHash, role, nickname],
      );
      const user = ins.rows[0];
      const { rawToken } = await createSessionForUser(user, {
        clientType: data.clientType,
        deviceName: data.deviceName,
        req,
      });

      await writeAudit(pool, { userId: user.id, event: 'signup', ip, detail: { clientType: data.clientType, nickname } });

      const profile = buildUserProfile(user, null, cfg);
      if (data.clientType === 'web') {
        setSessionCookie(res, rawToken, cfg);
        return res.status(201).json({ ok: true, user: profile });
      }
      return res.status(201).json({ ok: true, user: profile, token: rawToken });
    } catch (err) {
      if (err && err.code === '23505') {
        if (String(err.constraint || err.message || '').includes('nickname')) {
          return res.status(409).json({ error: '이미 사용 중인 닉네임입니다.', code: 'NICKNAME_EXISTS' });
        }
        return res.status(409).json({ error: '이미 사용 중인 아이디 또는 이메일입니다.', code: 'DUPLICATE_USER' });
      }
      return next(err);
    }
  });

  // 3. 로그인 (아이디 또는 이메일)
  router.post('/login', loginLimiter, async (req, res, next) => {
    try {
      const data = parseBody(LoginSchema, req.body, res);
      if (!data) return;

      const ip = getClientIp(req);
      const idLower = data.identifier.toLowerCase();
      const result = await pool.query(
        `SELECT id, username, email, password_hash, role, plan_code, cloud_addon,
                plan_purchased_at, must_change_password, created_at, nickname
           FROM users
          WHERE LOWER(username) = $1 OR LOWER(email) = $1
          LIMIT 1`,
        [idLower],
      );
      const user = result.rows[0];
      if (!user) {
        return res.status(401).json({ error: '아이디(이메일) 또는 비밀번호가 올바르지 않습니다.', code: 'INVALID_CREDENTIALS' });
      }

      const passOk = await verifyPassword(data.password, user.password_hash);
      if (!passOk) {
        await writeAudit(pool, { userId: user.id, event: 'login_failed', ip });
        return res.status(401).json({ error: '아이디(이메일) 또는 비밀번호가 올바르지 않습니다.', code: 'INVALID_CREDENTIALS' });
      }

      const effectiveRole = resolveEffectiveRole(user, cfg);
      if (effectiveRole !== user.role) {
        await pool.query('UPDATE users SET role = $2, last_login_at = NOW(), updated_at = NOW() WHERE id = $1', [
          user.id,
          effectiveRole,
        ]);
        user.role = effectiveRole;
      } else {
        await pool.query('UPDATE users SET last_login_at = NOW() WHERE id = $1', [user.id]);
      }

      const { rawToken } = await createSessionForUser(user, {
        clientType: data.clientType,
        deviceName: data.deviceName,
        req,
      });
      const activeLicense = await getUserActiveLicense(pool, user.id);
      const profile = buildUserProfile(user, activeLicense, cfg);

      await writeAudit(pool, { userId: user.id, event: 'login', ip, detail: { clientType: data.clientType } });

      if (data.clientType === 'web') {
        setSessionCookie(res, rawToken, cfg);
        return res.json({ ok: true, user: profile });
      }
      return res.json({ ok: true, user: profile, token: rawToken });
    } catch (err) {
      return next(err);
    }
  });

  // 4. 로그아웃
  router.post('/logout', async (req, res, next) => {
    try {
      const extracted = extractAuthToken(req, cfg);
      if (extracted) {
        const tokenHash = sha256Hex(extracted.token);
        const del = await pool.query('DELETE FROM sessions WHERE token_hash = $1 RETURNING user_id', [tokenHash]);
        if (del.rows[0]) {
          await writeAudit(pool, { userId: del.rows[0].user_id, event: 'logout', ip: getClientIp(req) });
        }
      }
      clearSessionCookie(res, cfg);
      return res.json({ ok: true });
    } catch (err) {
      return next(err);
    }
  });

  // 5. 아이디 찾기 (이메일로 아이디 발송)
  router.post('/find-id', emailLimiter, async (req, res, next) => {
    try {
      const data = parseBody(FindIdSchema, req.body, res);
      if (!data) return;

      const ip = getClientIp(req);
      const found = await pool.query('SELECT id, username, email FROM users WHERE LOWER(email) = LOWER($1) LIMIT 1', [
        data.email,
      ]);
      const user = found.rows[0];
      if (user) {
        await mailer.sendFindId({ toEmail: user.email, username: user.username });
        await writeAudit(pool, { userId: user.id, event: 'find_id', ip });
      }

      // 계정 존재 여부 열거 방지
      return res.json({
        ok: true,
        message: '입력하신 이메일로 등록된 계정이 있다면 아이디 안내 메일을 발송했습니다.',
      });
    } catch (err) {
      if (err?.message === 'BREVO_NOT_CONFIGURED') {
        return res.status(503).json({ error: '이메일 발송 서비스가 아직 설정되지 않았습니다.', code: 'MAIL_NOT_CONFIGURED' });
      }
      return next(err);
    }
  });

  // 6. 비밀번호 찾기 (인증번호 검증 → 임시 비밀번호 발급 및 이메일 발송)
  router.post('/reset-password', emailLimiter, async (req, res, next) => {
    try {
      const data = parseBody(ResetPasswordSchema, req.body, res);
      if (!data) return;

      const ip = getClientIp(req);
      const found = await pool.query(
        'SELECT id, username, email FROM users WHERE LOWER(username) = LOWER($1) AND LOWER(email) = LOWER($2) LIMIT 1',
        [data.username, data.email],
      );
      const user = found.rows[0];
      if (!user) {
        return res.status(400).json({ error: '인증번호 또는 계정 정보가 올바르지 않습니다.', code: 'INVALID_RESET_REQUEST' });
      }

      const verified = await verifyAndConsumeCode(data.email, 'reset_password', data.code);
      if (!verified.ok) {
        return res.status(400).json({ error: verified.error, code: 'INVALID_CODE' });
      }

      const tempPassword = generateTempPassword();
      const newHash = await hashPassword(tempPassword);

      const client = await pool.connect();
      try {
        await client.query('BEGIN');
        await client.query(
          'UPDATE users SET password_hash = $2, must_change_password = TRUE, updated_at = NOW() WHERE id = $1',
          [user.id, newHash],
        );
        // 기존 로그인 세션 전부 무효화
        await client.query('DELETE FROM sessions WHERE user_id = $1', [user.id]);
        await client.query('COMMIT');
      } catch (dbErr) {
        await client.query('ROLLBACK').catch(() => {});
        throw dbErr;
      } finally {
        client.release();
      }

      await mailer.sendTempPassword({ toEmail: user.email, username: user.username, tempPassword });
      await writeAudit(pool, { userId: user.id, event: 'password_reset', ip });

      return res.json({
        ok: true,
        message: '임시 비밀번호를 이메일로 발송했습니다. 로그인 후 반드시 새 비밀번호로 변경해 주세요.',
      });
    } catch (err) {
      if (err?.message === 'BREVO_NOT_CONFIGURED') {
        return res.status(503).json({ error: '이메일 발송 서비스가 아직 설정되지 않았습니다.', code: 'MAIL_NOT_CONFIGURED' });
      }
      return next(err);
    }
  });

  // 7. 비밀번호 변경 (로그인 상태)
  router.post('/change-password', requireAuth, async (req, res, next) => {
    try {
      const data = parseBody(ChangePasswordSchema, req.body, res);
      if (!data) return;

      const uRes = await pool.query('SELECT id, password_hash FROM users WHERE id = $1', [req.user.id]);
      const row = uRes.rows[0];
      if (!row || !(await verifyPassword(data.currentPassword, row.password_hash))) {
        return res.status(400).json({ error: '현재 비밀번호가 올바르지 않습니다.', code: 'INVALID_PASSWORD' });
      }

      const newHash = await hashPassword(data.newPassword);
      await pool.query(
        'UPDATE users SET password_hash = $2, must_change_password = FALSE, updated_at = NOW() WHERE id = $1',
        [req.user.id, newHash],
      );
      // 현재 세션을 제외한 다른 세션은 만료 처리
      await pool.query('DELETE FROM sessions WHERE user_id = $1 AND id <> $2', [req.user.id, req.authSession.id]);
      await writeAudit(pool, { userId: req.user.id, event: 'password_change', ip: getClientIp(req) });

      return res.json({ ok: true, message: '비밀번호가 변경되었습니다.' });
    } catch (err) {
      return next(err);
    }
  });

  // 7-1. 닉네임 설정/변경 (중복 불가, 최대 20자, 빈 값이면 해제)
  router.post('/nickname', requireAuth, async (req, res, next) => {
    try {
      const parsed = NicknameSchema.safeParse(req.body);
      if (!parsed.success) {
        return res.status(400).json({ error: parsed.error.issues[0]?.message || '닉네임 형식이 올바르지 않습니다.', code: 'VALIDATION_ERROR' });
      }
      const nickname = parsed.data.nickname || null;
      if (nickname && (await isNicknameTaken(nickname, req.user.id))) {
        return res.status(409).json({ error: '이미 사용 중인 닉네임입니다.', code: 'NICKNAME_EXISTS' });
      }
      try {
        await pool.query('UPDATE users SET nickname = $2, updated_at = NOW() WHERE id = $1', [req.user.id, nickname]);
      } catch (err) {
        if (err?.code === '23505') {
          return res.status(409).json({ error: '이미 사용 중인 닉네임입니다.', code: 'NICKNAME_EXISTS' });
        }
        throw err;
      }
      await writeAudit(pool, { userId: req.user.id, event: 'nickname_change', ip: getClientIp(req), detail: { nickname } });
      collabHub?.updateUserNickname?.(req.user.id, nickname);
      const activeLicense = await getUserActiveLicense(pool, req.user.id);
      const profile = buildUserProfile({ ...req.user, nickname }, activeLicense, cfg);
      return res.json({ ok: true, user: profile, message: nickname ? '닉네임이 변경되었습니다.' : '닉네임을 해제했습니다.' });
    } catch (err) {
      return next(err);
    }
  });

  // 8. 내 계정 및 라이선스 상태 조회 (웹/앱 공통, 오프라인 검증용 서명 licenseCert 갱신)
  router.get('/me', requireAuth, async (req, res, next) => {
    try {
      const activeLicense = await getUserActiveLicense(pool, req.user.id);
      const profile = buildUserProfile(req.user, activeLicense, cfg);
      return res.json({ ok: true, user: profile });
    } catch (err) {
      return next(err);
    }
  });

  return router;
}
