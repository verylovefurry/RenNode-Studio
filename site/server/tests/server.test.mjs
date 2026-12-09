import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs/promises';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { after, before, describe, it } from 'node:test';
import { createApp } from '../src/app.js';
import { loadConfig } from '../src/config.js';
import { verifyLicenseCert } from '../src/crypto.js';

/** Minimal in-memory PostgreSQL Pool adapter covering all queries used by the server routes. */
function createMockPool() {
  const users = [];
  const licenses = [];
  const sessions = [];
  const verifications = [];
  const audits = [];
  let seq = 1;

  async function query(sql, params = []) {
    const q = sql.replace(/\s+/g, ' ').trim();

    if (q === 'BEGIN' || q === 'COMMIT' || q === 'ROLLBACK') return { rows: [] };

    if (q.startsWith('INSERT INTO auth_audit_logs')) {
      audits.push({ id: seq++, user_id: params[0], event: params[1], ip_address: params[2], detail: params[3] });
      return { rows: [] };
    }

    if (q.startsWith('SELECT created_at FROM email_verifications')) {
      const [email, purpose] = params;
      const cutoff = Date.now() - 60_000;
      const hit = verifications.find(
        (v) => v.email.toLowerCase() === email.toLowerCase() && v.purpose === purpose && v.created_at.getTime() > cutoff,
      );
      return { rows: hit ? [{ created_at: hit.created_at }] : [] };
    }

    if (q.startsWith('UPDATE email_verifications SET consumed_at = NOW() WHERE LOWER(email)')) {
      const [email, purpose] = params;
      for (const v of verifications) {
        if (v.email.toLowerCase() === email.toLowerCase() && v.purpose === purpose && !v.consumed_at) {
          v.consumed_at = new Date();
        }
      }
      return { rows: [] };
    }

    if (q.startsWith('INSERT INTO email_verifications')) {
      const row = {
        id: seq++,
        email: params[0],
        purpose: params[1],
        code_hash: params[2],
        attempts: 0,
        expires_at: params[3],
        consumed_at: null,
        ip_address: params[4],
        created_at: new Date(),
      };
      verifications.push(row);
      return { rows: [row] };
    }

    if (q.startsWith('SELECT id, code_hash, attempts, expires_at FROM email_verifications')) {
      const [email, purpose] = params;
      const list = verifications
        .filter(
          (v) =>
            v.email.toLowerCase() === email.toLowerCase() &&
            v.purpose === purpose &&
            !v.consumed_at &&
            v.expires_at.getTime() > Date.now(),
        )
        .sort((a, b) => b.id - a.id);
      return { rows: list.slice(0, 1) };
    }

    if (q.startsWith('UPDATE email_verifications SET attempts = attempts + 1')) {
      const v = verifications.find((x) => x.id === params[0]);
      if (v) v.attempts += 1;
      return { rows: [] };
    }

    if (q.startsWith('UPDATE email_verifications SET consumed_at = NOW() WHERE id = $1')) {
      const v = verifications.find((x) => x.id === params[0]);
      if (v) v.consumed_at = new Date();
      return { rows: [] };
    }

    if (q.startsWith('SELECT id FROM users WHERE LOWER(email) = LOWER($1)')) {
      const u = users.find((x) => x.email.toLowerCase() === params[0].toLowerCase());
      return { rows: u ? [{ id: u.id }] : [] };
    }

    if (q.startsWith('SELECT id FROM users WHERE LOWER(username) = LOWER($1) AND LOWER(email) = LOWER($2)')) {
      const u = users.find(
        (x) => x.username.toLowerCase() === params[0].toLowerCase() && x.email.toLowerCase() === params[1].toLowerCase(),
      );
      return { rows: u ? [{ id: u.id }] : [] };
    }

    if (q.startsWith('SELECT id FROM users WHERE LOWER(username) = LOWER($1)')) {
      const u = users.find((x) => x.username.toLowerCase() === params[0].toLowerCase());
      return { rows: u ? [{ id: u.id }] : [] };
    }

    if (q.startsWith('SELECT id, username, email FROM users WHERE LOWER(email) = LOWER($1)')) {
      const u = users.find((x) => x.email.toLowerCase() === params[0].toLowerCase());
      return { rows: u ? [{ id: u.id, username: u.username, email: u.email }] : [] };
    }

    if (q.startsWith('SELECT id, username, email FROM users WHERE LOWER(username) = LOWER($1) AND LOWER(email) = LOWER($2)')) {
      const u = users.find(
        (x) => x.username.toLowerCase() === params[0].toLowerCase() && x.email.toLowerCase() === params[1].toLowerCase(),
      );
      return { rows: u ? [{ id: u.id, username: u.username, email: u.email }] : [] };
    }

    if (q.startsWith('SELECT id FROM users WHERE LOWER(nickname) = LOWER($1)')) {
      const u = users.find((x) => (x.nickname || '').toLowerCase() === String(params[0]).toLowerCase());
      return { rows: u ? [{ id: u.id }] : [] };
    }

    if (q.startsWith('SELECT username FROM users WHERE id = $1')) {
      const u = users.find((x) => x.id === Number(params[0]));
      return { rows: u ? [{ username: u.username }] : [] };
    }

    if (q.startsWith('INSERT INTO users')) {
      const row = {
        id: seq++,
        username: params[0],
        email: params[1],
        password_hash: params[2],
        email_verified: true,
        role: params[3],
        plan_code: 'free',
        cloud_addon: 'none',
        plan_purchased_at: null,
        must_change_password: false,
        created_at: new Date(),
        updated_at: new Date(),
        last_login_at: new Date(),
        nickname: params[4] ?? null,
      };
      if (row.nickname && users.some((x) => (x.nickname || '').toLowerCase() === row.nickname.toLowerCase())) {
        const err = new Error('duplicate key value violates unique constraint "idx_users_nickname_lower"');
        err.code = '23505';
        throw err;
      }
      users.push(row);
      return { rows: [row] };
    }

    if (q.startsWith('SELECT id, username, email, password_hash')) {
      const needle = params[0].toLowerCase();
      const u = users.find((x) => x.username.toLowerCase() === needle || x.email.toLowerCase() === needle);
      return { rows: u ? [u] : [] };
    }

    if (q.startsWith('SELECT id, password_hash FROM users WHERE id = $1')) {
      const u = users.find((x) => x.id === params[0]);
      return { rows: u ? [{ id: u.id, password_hash: u.password_hash }] : [] };
    }

    if (q.startsWith('SELECT id, username, email, role, plan_code')) {
      const u = users.find((x) => x.id === params[0]);
      return { rows: u ? [{ ...u }] : [] };
    }

    if (q.startsWith('UPDATE users SET role = $2')) {
      const u = users.find((x) => x.id === params[0]);
      if (u) u.role = params[1];
      return { rows: [] };
    }

    if (q.startsWith('UPDATE users SET last_login_at = NOW()')) {
      return { rows: [] };
    }

    if (q.startsWith('UPDATE users SET password_hash = $2, must_change_password = TRUE')) {
      const u = users.find((x) => x.id === params[0]);
      if (u) {
        u.password_hash = params[1];
        u.must_change_password = true;
      }
      return { rows: [] };
    }

    if (q.startsWith('UPDATE users SET password_hash = $2, must_change_password = FALSE')) {
      const u = users.find((x) => x.id === params[0]);
      if (u) {
        u.password_hash = params[1];
        u.must_change_password = false;
      }
      return { rows: [] };
    }

    if (q.startsWith("UPDATE users SET plan_code = 'free'")) {
      const u = users.find((x) => x.id === params[0]);
      if (u) {
        u.plan_code = 'free';
        u.plan_purchased_at = null;
      }
      return { rows: [] };
    }

    if (q.startsWith('UPDATE users SET plan_code = $2')) {
      const u = users.find((x) => x.id === params[0]);
      if (u) {
        u.plan_code = params[1];
        u.plan_purchased_at = new Date();
      }
      return { rows: [] };
    }

    if (q.startsWith('INSERT INTO sessions')) {
      const row = {
        id: seq++,
        user_id: params[0],
        token_hash: params[1],
        client_type: params[2],
        device_name: params[3],
        ip_address: params[4],
        user_agent: params[5],
        expires_at: params[6],
        created_at: new Date(),
        last_seen_at: new Date(),
      };
      sessions.push(row);
      return { rows: [row] };
    }

    if (q.startsWith('SELECT s.id AS session_id')) {
      const s = sessions.find((x) => x.token_hash === params[0] && x.expires_at.getTime() > Date.now());
      if (!s) return { rows: [] };
      const u = users.find((x) => x.id === s.user_id);
      if (!u) return { rows: [] };
      return { rows: [{ ...u, session_id: s.id, client_type: s.client_type, expires_at: s.expires_at }] };
    }

    if (q.startsWith('UPDATE sessions SET last_seen_at')) return { rows: [] };

    if (q.startsWith('DELETE FROM sessions WHERE token_hash = $1')) {
      const idx = sessions.findIndex((x) => x.token_hash === params[0]);
      if (idx === -1) return { rows: [] };
      const [removed] = sessions.splice(idx, 1);
      return { rows: [{ user_id: removed.user_id }] };
    }

    if (q.startsWith('DELETE FROM sessions WHERE user_id = $1 AND id <> $2')) {
      for (let i = sessions.length - 1; i >= 0; i -= 1) {
        if (sessions[i].user_id === params[0] && sessions[i].id !== params[1]) sessions.splice(i, 1);
      }
      return { rows: [] };
    }

    if (q.startsWith('DELETE FROM sessions WHERE user_id = $1')) {
      for (let i = sessions.length - 1; i >= 0; i -= 1) {
        if (sessions[i].user_id === params[0]) sessions.splice(i, 1);
      }
      return { rows: [] };
    }

    if (q.startsWith('SELECT id, license_key, plan_code, status, source, order_ref, issued_at FROM licenses WHERE user_id')) {
      const list = licenses
        .filter((l) => l.user_id === params[0] && l.status === 'active')
        .sort((a, b) => b.id - a.id);
      return { rows: list.slice(0, 1) };
    }

    if (q.startsWith('SELECT id, user_id, license_key')) {
      const hit = licenses.find((l) => l.order_ref === params[0]);
      return { rows: hit ? [hit] : [] };
    }

    if (q.startsWith("UPDATE licenses SET status = 'revoked'")) {
      for (const l of licenses) {
        if (l.user_id === params[0] && l.status === 'active') {
          l.status = 'revoked';
          l.revoked_at = new Date();
        }
      }
      return { rows: [] };
    }

    if (q.startsWith('INSERT INTO licenses')) {
      const row = {
        id: seq++,
        user_id: params[0],
        license_key: params[1],
        plan_code: params[2],
        status: 'active',
        source: params[3],
        order_ref: params[4],
        granted_by: params[5],
        note: params[6],
        issued_at: new Date(),
        revoked_at: null,
      };
      licenses.push(row);
      return { rows: [row] };
    }

    if (q.startsWith('SELECT u.id, u.username, u.email, u.role, u.plan_code')) {
      const rows = users.map((u) => {
        const l = licenses.find((x) => x.user_id === u.id && x.status === 'active');
        return {
          ...u,
          license_key: l?.license_key || null,
          license_plan_code: l?.plan_code || null,
          license_status: l?.status || null,
          license_issued_at: l?.issued_at || null,
        };
      });
      return { rows };
    }

    throw new Error(`Unhandled mock SQL: ${q}`);
  }

  return {
    query,
    async connect() {
      return { query, release() {} };
    },
    _resetCooldowns() {
      for (const v of verifications) v.created_at = new Date(Date.now() - 120_000);
    },
  };
}

describe('RenNode Studio Auth, Brevo Mail & License API', () => {
  let server;
  let baseUrl;
  let tmpStaticDir;
  let pool;
  let pubPem;
  let cfg;
  const sentEmails = [];

  before(async () => {
    tmpStaticDir = await fs.mkdtemp(path.join(os.tmpdir(), 'rennode-static-'));
    await fs.writeFile(path.join(tmpStaticDir, 'index.html'), '<!doctype html><html><body>RenNode</body></html>', 'utf8');

    const { privateKey, publicKey } = crypto.generateKeyPairSync('ec', { namedCurve: 'prime256v1' });
    const privPem = privateKey.export({ type: 'pkcs8', format: 'pem' }).toString();
    pubPem = publicKey.export({ type: 'spki', format: 'pem' }).toString();

    cfg = loadConfig({
      NODE_ENV: 'test',
      PORT: '0',
      APP_ORIGIN: 'https://rennode.com',
      LEGACY_HOSTS: 'rennode.duckdns.org',
      SESSION_SECRET: 's'.repeat(64),
      CODE_HMAC_SECRET: 'c'.repeat(64),
      ADMIN_EMAILS: 'admin@example.com',
      ADMIN_API_KEY: 'test-admin-secret-key-123456',
      LICENSE_SIGNING_PRIVATE_KEY_PEM: privPem,
      LICENSE_SIGNING_PUBLIC_KEY_PEM: pubPem,
      STATIC_DIR: tmpStaticDir,
    });

    pool = createMockPool();
    const mailer = {
      isConfigured: true,
      async sendVerificationCode(payload) {
        sentEmails.push({ type: 'code', ...payload });
      },
      async sendFindId(payload) {
        sentEmails.push({ type: 'find_id', ...payload });
      },
      async sendTempPassword(payload) {
        sentEmails.push({ type: 'temp_password', ...payload });
      },
      async sendPlanGranted(payload) {
        sentEmails.push({ type: 'plan_granted', ...payload });
      },
    };

    const app = createApp({ pool, cfg, mailer, disableRateLimit: true });
    await new Promise((resolve) => {
      server = app.listen(0, '127.0.0.1', () => {
        const addr = server.address();
        baseUrl = `http://127.0.0.1:${addr.port}`;
        resolve();
      });
    });
  });

  after(async () => {
    await new Promise((resolve) => server.close(resolve));
    await fs.rm(tmpStaticDir, { recursive: true, force: true });
  });

  it('healthz, security headers, and malformed percent-encoding 400 work', async () => {
    const h = await fetch(`${baseUrl}/healthz`);
    assert.equal(h.status, 200);
    assert.equal(await h.text(), 'ok\n');
    assert.equal(h.headers.get('x-frame-options'), 'DENY');
    assert.equal(h.headers.get('x-content-type-options'), 'nosniff');
    assert.match(h.headers.get('content-security-policy') || '', /frame-ancestors 'none'/);

    const bad = await fetch(`${baseUrl}/%E0%A4%A`);
    assert.equal(bad.status, 400);
  });

  it('redirects web pages on the legacy host but keeps its API answering', async () => {
    const get = (p) =>
      new Promise((resolve, reject) => {
        const u = new URL(p, baseUrl);
        const r = http.request(
          { hostname: u.hostname, port: u.port, path: u.pathname + u.search, headers: { Host: 'rennode.duckdns.org' } },
          (res) => {
            res.resume();
            resolve(res);
          },
        );
        r.on('error', reject);
        r.end();
      });
    const page = await get('/terms.html?lang=en');
    assert.equal(page.statusCode, 301);
    assert.equal(page.headers.location, 'https://rennode.com/terms.html?lang=en');
    assert.equal((await get('/api/auth/me')).statusCode, 401);
    assert.equal((await get('/healthz')).statusCode, 200);
  });

  it('unauthenticated /api/auth/me returns 401 with no-store header', async () => {
    const res = await fetch(`${baseUrl}/api/auth/me`);
    assert.equal(res.status, 401);
    assert.equal(res.headers.get('cache-control'), 'no-store, private');
  });

  it('blocks cross-origin CSRF requests with 403', async () => {
    const res = await fetch(`${baseUrl}/api/auth/find-id`, {
      method: 'POST',
      headers: {
        'content-type': 'application/json',
        origin: 'https://evil.example',
        'sec-fetch-site': 'cross-site',
      },
      body: JSON.stringify({ email: 'user@example.com' }),
    });
    assert.equal(res.status, 403);
    const body = await res.json();
    assert.equal(body.code, 'CSRF_FORBIDDEN');
  });

  it('checks nickname availability before signup and rejects taken or reserved nicknames', async () => {
    const check = async (nickname) => {
      const r = await fetch(`${baseUrl}/api/auth/nickname/check`, {
        method: 'POST',
        headers: { 'content-type': 'application/json', 'x-rennode-client': 'desktop' },
        body: JSON.stringify({ nickname }),
      });
      return { status: r.status, json: await r.json() };
    };
    const free = await check('  Fresh   Name ');
    assert.equal(free.status, 200);
    assert.equal(free.json.available, true);
    assert.equal(free.json.nickname, 'Fresh Name');
    // The operator's nickname is reserved for every other account, in any letter case.
    const reserved = await check('minong');
    assert.equal(reserved.json.available, false);
    const empty = await check('   ');
    assert.equal(empty.status, 400);
    const long = await check('가'.repeat(21));
    assert.equal(long.status, 400);

    // Signing up with a nickname another account holds is refused before the email code is used.
    await fetch(`${baseUrl}/api/auth/send-code`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ email: 'nick-a@example.com', purpose: 'signup' }),
    });
    const mailA = sentEmails.filter((m) => m.type === 'code' && m.purpose === 'signup').at(-1);
    const regA = await fetch(`${baseUrl}/api/auth/register`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-rennode-client': 'desktop' },
      body: JSON.stringify({ username: 'nick_a', email: 'nick-a@example.com', password: 'Password123!', code: mailA.code, clientType: 'app', nickname: 'Taken Name' }),
    });
    assert.equal(regA.status, 201);
    assert.equal((await check('taken name')).json.available, false);

    await fetch(`${baseUrl}/api/auth/send-code`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ email: 'nick-b@example.com', purpose: 'signup' }),
    });
    const mailB = sentEmails.filter((m) => m.type === 'code' && m.purpose === 'signup').at(-1);
    const regB = await fetch(`${baseUrl}/api/auth/register`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-rennode-client': 'desktop' },
      body: JSON.stringify({ username: 'nick_b', email: 'nick-b@example.com', password: 'Password123!', code: mailB.code, clientType: 'app', nickname: 'TAKEN name' }),
    });
    assert.equal(regB.status, 409);
    assert.equal((await regB.json()).code, 'NICKNAME_EXISTS');
    const regReserved = await fetch(`${baseUrl}/api/auth/register`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-rennode-client': 'desktop' },
      body: JSON.stringify({ username: 'nick_b', email: 'nick-b@example.com', password: 'Password123!', code: mailB.code, clientType: 'app', nickname: 'Minong' }),
    });
    assert.equal(regReserved.status, 409);
    // The code was not consumed by the refused attempts, so the same signup succeeds with a free nickname.
    const regOk = await fetch(`${baseUrl}/api/auth/register`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-rennode-client': 'desktop' },
      body: JSON.stringify({ username: 'nick_b', email: 'nick-b@example.com', password: 'Password123!', code: mailB.code, clientType: 'app', nickname: 'Other Name' }),
    });
    assert.equal(regOk.status, 201);
  });

  it('completes full signup (email code) -> login -> find-id -> reset-password -> change-password -> license grant & ECDSA verify', async () => {
    // 1. Send signup code
    const codeRes = await fetch(`${baseUrl}/api/auth/send-code`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ email: 'tester@example.com', purpose: 'signup' }),
    });
    assert.equal(codeRes.status, 200);
    const signupMail = sentEmails.filter((m) => m.type === 'code' && m.purpose === 'signup').at(-1);
    assert.ok(signupMail && /^\d{6}$/.test(signupMail.code));

    // 2. Register as desktop app (gets Bearer token)
    const regRes = await fetch(`${baseUrl}/api/auth/register`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-rennode-client': 'desktop' },
      body: JSON.stringify({
        username: 'minong_dev',
        email: 'tester@example.com',
        password: 'InitialPassword1!',
        code: signupMail.code,
        clientType: 'app',
        deviceName: 'Win11-PC',
        nickname: '  Tester   One ',
      }),
    });
    assert.equal(regRes.status, 201);
    const regBody = await regRes.json();
    assert.equal(regBody.user.username, 'minong_dev');
    assert.equal(regBody.user.nickname, 'Tester One');
    assert.equal(regBody.user.planCode, 'free');
    assert.equal(regBody.user.maskedEmail, 'te****@example.com');
    assert.ok(regBody.token);

    // Non-admin cannot call admin grant endpoint
    const forbiddenGrant = await fetch(`${baseUrl}/api/admin/licenses/grant`, {
      method: 'POST',
      headers: {
        'content-type': 'application/json',
        authorization: `Bearer ${regBody.token}`,
        'x-rennode-client': 'desktop',
      },
      body: JSON.stringify({ username: 'minong_dev', planCode: 'pro' }),
    });
    assert.equal(forbiddenGrant.status, 403);

    // 3. Find ID via email
    const findRes = await fetch(`${baseUrl}/api/auth/find-id`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ email: 'tester@example.com' }),
    });
    assert.equal(findRes.status, 200);
    const idMail = sentEmails.find((m) => m.type === 'find_id');
    assert.equal(idMail.username, 'minong_dev');

    // 4. Reset password (send-code -> reset-password -> temp password emailed)
    pool._resetCooldowns();
    const resetCodeRes = await fetch(`${baseUrl}/api/auth/send-code`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ email: 'tester@example.com', username: 'minong_dev', purpose: 'reset_password' }),
    });
    assert.equal(resetCodeRes.status, 200);
    const resetMail = sentEmails.find((m) => m.type === 'code' && m.purpose === 'reset_password');
    assert.ok(resetMail);

    const resetRes = await fetch(`${baseUrl}/api/auth/reset-password`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ username: 'minong_dev', email: 'tester@example.com', code: resetMail.code }),
    });
    assert.equal(resetRes.status, 200);
    const tempMail = sentEmails.find((m) => m.type === 'temp_password');
    assert.ok(tempMail && tempMail.tempPassword.length >= 12);

    // Old session should be invalidated after password reset
    const oldMe = await fetch(`${baseUrl}/api/auth/me`, {
      headers: { authorization: `Bearer ${regBody.token}`, 'x-rennode-client': 'desktop' },
    });
    assert.equal(oldMe.status, 401);

    // 5. Login with temp password & change password
    const loginRes = await fetch(`${baseUrl}/api/auth/login`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-rennode-client': 'desktop' },
      body: JSON.stringify({ identifier: 'minong_dev', password: tempMail.tempPassword, clientType: 'app' }),
    });
    assert.equal(loginRes.status, 200);
    const loginBody = await loginRes.json();
    assert.equal(loginBody.user.mustChangePassword, true);

    const chgRes = await fetch(`${baseUrl}/api/auth/change-password`, {
      method: 'POST',
      headers: {
        'content-type': 'application/json',
        authorization: `Bearer ${loginBody.token}`,
        'x-rennode-client': 'desktop',
      },
      body: JSON.stringify({ currentPassword: tempMail.tempPassword, newPassword: 'NewStrongPassword2!' }),
    });
    assert.equal(chgRes.status, 200);

    // 6. Grant Pro plan & unique license via Admin API key
    const grantRes = await fetch(`${baseUrl}/api/admin/licenses/grant`, {
      method: 'POST',
      headers: {
        'content-type': 'application/json',
        'x-admin-api-key': 'test-admin-secret-key-123456',
      },
      body: JSON.stringify({ username: 'minong_dev', planCode: 'pro', orderRef: 'ORDER-TEST-001', note: '테스트 구매' }),
    });
    assert.equal(grantRes.status, 200);
    const grantBody = await grantRes.json();
    assert.equal(grantBody.user.planCode, 'pro');
    assert.match(grantBody.user.license.licenseKey, /^RNND-PRO-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}$/);

    // Verify ECDSA P-256 IEEE-P1363 signed licenseCert
    const verifiedPayload = verifyLicenseCert(grantBody.user.licenseCert, pubPem);
    assert.ok(verifiedPayload);
    assert.equal(verifiedPayload.plan, 'pro');
    assert.equal(verifiedPayload.u, 'minong_dev');
    assert.equal(verifiedPayload.key, grantBody.user.license.licenseKey);

    // 7. Logout invalidates token
    const logoutRes = await fetch(`${baseUrl}/api/auth/logout`, {
      method: 'POST',
      headers: { authorization: `Bearer ${loginBody.token}`, 'x-rennode-client': 'desktop' },
    });
    assert.equal(logoutRes.status, 200);
    const afterLogout = await fetch(`${baseUrl}/api/auth/me`, {
      headers: { authorization: `Bearer ${loginBody.token}`, 'x-rennode-client': 'desktop' },
    });
    assert.equal(afterLogout.status, 401);
  });
});
