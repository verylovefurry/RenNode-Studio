import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { after, before, describe, it } from 'node:test';
import { WebSocket } from 'ws';
import { createApp } from '../src/app.js';
import { createCollabHub } from '../src/collabWs.js';
import { loadConfig } from '../src/config.js';
import { createLocalDiskStorage } from '../src/storageService.js';

function createCollabMockPool() {
  const users = [];
  const licenses = [];
  const sessions = [];
  const verifications = [];
  const audits = [];
  const cloudProjects = [];
  const cloudMembers = [];
  const cloudAssets = [];
  const invitations = [];
  const notifications = [];
  let seq = 1;

  async function query(sql, params = []) {
    const q = sql.replace(/\s+/g, ' ').trim();

    if (q === 'BEGIN' || q === 'COMMIT' || q === 'ROLLBACK') return { rows: [] };
    if (q.startsWith('INSERT INTO auth_audit_logs')) {
      audits.push({ id: seq++, user_id: params[0], event: params[1] });
      return { rows: [] };
    }
    if (q.startsWith('UPDATE sessions SET last_seen_at = NOW()')) return { rows: [] };

    if (q.startsWith('SELECT s.id AS session_id, s.client_type, s.expires_at, u.id')) {
      const s = sessions.find((x) => x.token_hash === params[0] && x.expires_at.getTime() > Date.now());
      if (!s) return { rows: [] };
      const u = users.find((x) => x.id === s.user_id);
      if (!u) return { rows: [] };
      return {
        rows: [
          {
            session_id: s.id,
            client_type: s.client_type,
            expires_at: s.expires_at,
            id: u.id,
            username: u.username,
            email: u.email,
            role: u.role,
            plan_code: u.plan_code,
            cloud_addon: u.cloud_addon,
            plan_purchased_at: u.plan_purchased_at,
            must_change_password: u.must_change_password,
            created_at: u.created_at,
            nickname: u.nickname || null,
          },
        ],
      };
    }

    if (q.startsWith('SELECT u.id, u.username, u.nickname FROM sessions s JOIN users u')) {
      const s = sessions.find((x) => x.token_hash === params[0] && x.expires_at.getTime() > Date.now());
      if (!s) return { rows: [] };
      const u = users.find((x) => x.id === s.user_id);
      return { rows: u ? [{ id: u.id, username: u.username, nickname: u.nickname || null }] : [] };
    }

    if (q.startsWith('SELECT id FROM users WHERE LOWER(username) = LOWER($1)')) {
      const u = users.find((x) => x.username.toLowerCase() === params[0].toLowerCase());
      return { rows: u ? [{ id: u.id }] : [] };
    }

    if (q.startsWith('SELECT id, username FROM users WHERE LOWER(username) = LOWER($1)')) {
      const u = users.find((x) => x.username.toLowerCase() === params[0].toLowerCase());
      return { rows: u ? [{ id: u.id, username: u.username, nickname: u.nickname || null }] : [] };
    }

    if (q.startsWith('SELECT id FROM users WHERE LOWER(nickname) = LOWER($1)')) {
      const u = users.find((x) => (x.nickname || '').toLowerCase() === String(params[0]).toLowerCase());
      return { rows: u ? [{ id: u.id }] : [] };
    }

    if (q.startsWith('SELECT username FROM users WHERE id = $1')) {
      const u = users.find((x) => x.id === Number(params[0]));
      return { rows: u ? [{ username: u.username }] : [] };
    }

    if (q.startsWith('UPDATE users SET nickname = $2')) {
      const nick = params[1];
      if (nick && users.some((x) => x.id !== Number(params[0]) && (x.nickname || '').toLowerCase() === nick.toLowerCase())) {
        const err = new Error('duplicate key value violates unique constraint "idx_users_nickname_lower"');
        err.code = '23505';
        throw err;
      }
      const u = users.find((x) => x.id === Number(params[0]));
      if (u) u.nickname = nick;
      return { rows: [], rowCount: u ? 1 : 0 };
    }

    if (q.startsWith('UPDATE users SET cloud_addon = CASE WHEN LOWER(username) = $3')) {
      const u = users.find((x) => x.id === Number(params[0]));
      if (!u) return { rows: [] };
      u.cloud_addon = u.username.toLowerCase() === params[2] ? 'cloud_team' : params[1];
      return { rows: [{ ...u }] };
    }

    if (q.startsWith('SELECT id, license_key, plan_code, status, source, order_ref, issued_at FROM licenses')) {
      const hit = licenses.filter((l) => l.user_id === Number(params[0]) && l.status === 'active');
      return { rows: hit.slice(-1) };
    }

    // Collab project queries
    if (q.startsWith('SELECT COALESCE(SUM(storage_bytes), 0)::bigint AS total FROM cloud_projects')) {
      const total = cloudProjects
        .filter((p) => p.owner_user_id === Number(params[0]))
        .reduce((acc, p) => acc + Number(p.storage_bytes || 0), 0);
      return { rows: [{ total }] };
    }

    if (q.startsWith('SELECT COALESCE(SUM(size_bytes), 0)::bigint AS total FROM cloud_project_assets')) {
      const total = cloudAssets
        .filter((a) => a.project_id === params[0])
        .reduce((acc, a) => acc + Number(a.size_bytes || 0), 0);
      return { rows: [{ total }] };
    }

    if (q.startsWith('SELECT cp.id, cp.name, cp.revision, cp.storage_bytes, cp.updated_at, cp.created_at, m.role')) {
      const uid = Number(params[0]);
      const rows = cloudMembers
        .filter((m) => m.user_id === uid)
        .map((m) => {
          const cp = cloudProjects.find((p) => p.id === m.project_id);
          if (!cp) return null;
          const owner = users.find((u) => u.id === cp.owner_user_id);
          const cnt = cloudMembers.filter((x) => x.project_id === cp.id).length;
          return {
            id: cp.id,
            name: cp.name,
            revision: cp.revision,
            storage_bytes: cp.storage_bytes,
            updated_at: cp.updated_at,
            created_at: cp.created_at,
            role: m.role,
            owner_username: owner?.username || '',
            member_count: cnt,
          };
        })
        .filter(Boolean);
      return { rows };
    }

    if (q.startsWith('SELECT COUNT(*)::int AS cnt FROM notifications')) {
      const cnt = notifications.filter((n) => n.user_id === Number(params[0]) && !n.is_read).length;
      return { rows: [{ cnt }] };
    }

    if (q.startsWith('SELECT id FROM cloud_projects WHERE id = $1')) {
      const cp = cloudProjects.find((p) => p.id === params[0]);
      return { rows: cp ? [{ id: cp.id }] : [] };
    }

    if (q.startsWith('INSERT INTO cloud_projects')) {
      const cp = {
        id: params[0],
        owner_user_id: Number(params[1]),
        name: params[2],
        revision: 1,
        storage_bytes: Number(params[3]),
        snapshot_path: params[4],
        created_at: new Date(),
        updated_at: new Date(),
      };
      cloudProjects.push(cp);
      return { rows: [cp] };
    }

    if (q.startsWith('INSERT INTO cloud_project_members')) {
      const exists = cloudMembers.find((m) => m.project_id === params[0] && m.user_id === Number(params[1]));
      if (!exists) {
        const role = q.includes("'owner'") ? 'owner' : 'editor';
        cloudMembers.push({ project_id: params[0], user_id: Number(params[1]), role, joined_at: new Date() });
      }
      return { rows: [] };
    }

    if (q.startsWith('SELECT cp.id, cp.owner_user_id, cp.name, cp.revision, cp.storage_bytes, cp.snapshot_path')) {
      const m = cloudMembers.find((x) => x.project_id === params[0] && x.user_id === Number(params[1]));
      if (!m) return { rows: [] };
      const cp = cloudProjects.find((p) => p.id === m.project_id);
      if (!cp) return { rows: [] };
      const owner = users.find((u) => u.id === cp.owner_user_id);
      return {
        rows: [
          {
            ...cp,
            my_role: m.role,
            owner_username: owner.username,
            owner_role: owner.role,
            owner_cloud_addon: owner.cloud_addon,
          },
        ],
      };
    }

    if (q.startsWith('SELECT m.user_id, m.role, m.joined_at, u.username')) {
      const rows = cloudMembers
        .filter((m) => m.project_id === params[0])
        .map((m) => {
          const u = users.find((x) => x.id === m.user_id);
          return { user_id: m.user_id, role: m.role, joined_at: m.joined_at, username: u.username, plan_code: u.plan_code };
        });
      return { rows };
    }

    if (q.startsWith('SELECT pi.id, pi.invitee_user_id, u.username AS invitee_username, u.nickname AS invitee_nickname, pi.status')) {
      const rows = invitations
        .filter((i) => i.project_id === params[0] && i.status === 'pending')
        .map((i) => {
          const u = users.find((x) => x.id === i.invitee_user_id);
          return { id: i.id, invitee_user_id: i.invitee_user_id, invitee_username: u.username, status: i.status, created_at: i.created_at };
        });
      return { rows };
    }

    if (q.startsWith('SELECT rel_path, sha256, size_bytes, updated_at FROM cloud_project_assets')) {
      return { rows: cloudAssets.filter((a) => a.project_id === params[0]) };
    }

    if (q.startsWith('UPDATE cloud_projects SET revision = revision + 1')) {
      const cp = cloudProjects.find((p) => p.id === params[0]);
      if (!cp) return { rows: [] };
      cp.revision += 1;
      cp.name = params[1];
      cp.storage_bytes = Number(params[2]);
      cp.updated_at = new Date();
      return { rows: [{ revision: cp.revision }] };
    }

    if (q.startsWith('UPDATE cloud_projects SET revision = $2')) {
      const cp = cloudProjects.find((p) => p.id === params[0]);
      if (cp) {
        cp.revision = Number(params[1]);
        cp.name = params[2];
        cp.storage_bytes = Number(params[3]);
        cp.updated_at = new Date();
      }
      return { rows: [] };
    }

    if (q.startsWith('DELETE FROM cloud_projects WHERE id = $1')) {
      const idx = cloudProjects.findIndex((p) => p.id === params[0]);
      if (idx >= 0) cloudProjects.splice(idx, 1);
      return { rows: [] };
    }

    if (q.startsWith('SELECT size_bytes, sha256 FROM cloud_project_assets')) {
      const a = cloudAssets.find((x) => x.project_id === params[0] && x.rel_path === params[1]);
      return { rows: a ? [a] : [] };
    }

    if (q.startsWith('INSERT INTO cloud_project_assets')) {
      let a = cloudAssets.find((x) => x.project_id === params[0] && x.rel_path === params[1]);
      if (a) {
        a.sha256 = params[2];
        a.size_bytes = Number(params[3]);
        a.updated_by = Number(params[4]);
        a.updated_at = new Date();
      } else {
        a = {
          project_id: params[0],
          rel_path: params[1],
          sha256: params[2],
          size_bytes: Number(params[3]),
          updated_by: Number(params[4]),
          updated_at: new Date(),
        };
        cloudAssets.push(a);
      }
      return { rows: [] };
    }

    if (q.startsWith('UPDATE cloud_projects SET storage_bytes = GREATEST')) {
      const cp = cloudProjects.find((p) => p.id === params[0]);
      if (cp) cp.storage_bytes = Math.max(0, Number(cp.storage_bytes) - Number(params[1]) + Number(params[2]));
      return { rows: [] };
    }

    if (q.startsWith('SELECT id, name, revision, snapshot_path FROM cloud_projects')) {
      const cp = cloudProjects.find((p) => p.id === params[0]);
      return { rows: cp ? [cp] : [] };
    }

    if (q.startsWith('SELECT role FROM cloud_project_members WHERE project_id = $1 AND user_id = $2')) {
      const m = cloudMembers.find((x) => x.project_id === params[0] && x.user_id === Number(params[1]));
      return { rows: m ? [{ role: m.role }] : [] };
    }

    if (q.startsWith('SELECT 1 FROM cloud_project_members')) {
      const m = cloudMembers.find((x) => x.project_id === params[0] && x.user_id === Number(params[1]));
      return { rows: m ? [{ ok: 1 }] : [] };
    }

    if (q.startsWith("SELECT id FROM project_invitations WHERE project_id = $1 AND invitee_user_id = $2 AND status = 'pending'")) {
      const i = invitations.find((x) => x.project_id === params[0] && x.invitee_user_id === Number(params[1]) && x.status === 'pending');
      return { rows: i ? [{ id: i.id }] : [] };
    }

    if (q.startsWith('SELECT COUNT(*)::int AS cnt FROM cloud_project_members')) {
      return { rows: [{ cnt: cloudMembers.filter((m) => m.project_id === params[0]).length }] };
    }

    if (q.startsWith("SELECT COUNT(*)::int AS cnt FROM project_invitations WHERE project_id = $1 AND status = 'pending'")) {
      return { rows: [{ cnt: invitations.filter((i) => i.project_id === params[0] && i.status === 'pending').length }] };
    }

    if (q.startsWith('INSERT INTO project_invitations')) {
      const row = {
        id: seq++,
        project_id: params[0],
        inviter_user_id: Number(params[1]),
        invitee_user_id: Number(params[2]),
        status: 'pending',
        created_at: new Date(),
        responded_at: null,
      };
      invitations.push(row);
      return { rows: [row] };
    }

    if (q.startsWith('INSERT INTO notifications')) {
      const m = q.match(/'(team_invite|invite_accepted|invite_declined|member_removed)'/);
      const notifType = m ? m[1] : 'info';
      const row = {
        id: seq++,
        user_id: Number(params[0]),
        type: notifType,
        title: params[1],
        body: params[2],
        payload: JSON.parse(params[3]),
        is_read: false,
        created_at: new Date(),
      };
      notifications.push(row);
      return { rows: [row] };
    }

    if (q.startsWith("UPDATE project_invitations SET status = 'revoked'")) {
      const i = invitations.find((x) => x.id === Number(params[0]) && x.project_id === params[1] && x.status === 'pending');
      if (i) i.status = 'revoked';
      return { rows: [] };
    }

    if (q.startsWith('DELETE FROM cloud_project_members')) {
      const idx = cloudMembers.findIndex((m) => m.project_id === params[0] && m.user_id === Number(params[1]));
      if (idx >= 0) cloudMembers.splice(idx, 1);
      return { rows: [] };
    }

    if (q.startsWith('SELECT n.id, n.type, n.title, n.body, n.payload, n.is_read, n.created_at, pi.status')) {
      const rows = notifications
        .filter((n) => n.user_id === Number(params[0]))
        .slice()
        .sort((a, b) => b.id - a.id)
        .map((n) => {
          const invId = n.payload?.invitationId ? Number(n.payload.invitationId) : null;
          const inv = invId ? invitations.find((i) => i.id === invId) : null;
          return { ...n, invitation_status: inv?.status || null };
        });
      return { rows };
    }

    if (q.startsWith('UPDATE notifications SET is_read = TRUE WHERE user_id = $1 AND is_read = FALSE')) {
      for (const n of notifications) if (n.user_id === Number(params[0])) n.is_read = true;
      return { rows: [] };
    }

    if (q.startsWith("UPDATE notifications SET is_read = TRUE WHERE user_id = $1 AND type = 'team_invite'")) {
      for (const n of notifications) {
        if (n.user_id === Number(params[0]) && String(n.payload?.invitationId) === String(params[1])) n.is_read = true;
      }
      return { rows: [] };
    }

    if (q.startsWith('SELECT pi.id, pi.project_id, pi.inviter_user_id, pi.invitee_user_id, pi.status, cp.name AS project_name')) {
      const i = invitations.find((x) => x.id === Number(params[0]));
      if (!i) return { rows: [] };
      const cp = cloudProjects.find((p) => p.id === i.project_id);
      const owner = cp ? users.find((u) => u.id === cp.owner_user_id) : null;
      return {
        rows: cp && owner ? [{ ...i, project_name: cp.name, owner_id: owner.id, owner_role: owner.role, owner_cloud_addon: owner.cloud_addon }] : [],
      };
    }

    if (q.startsWith("UPDATE project_invitations SET status = 'accepted'")) {
      const i = invitations.find((x) => x.id === Number(params[0]));
      if (i) i.status = 'accepted';
      return { rows: [] };
    }

    if (q.startsWith("UPDATE project_invitations SET status = 'declined'")) {
      const i = invitations.find((x) => x.id === Number(params[0]));
      if (i) i.status = 'declined';
      return { rows: [] };
    }

    throw new Error(`Unhandled mock SQL: ${q}`);
  }

  function seedUser({ username, email, role = 'user', planCode = 'free', cloudAddon = 'none' }) {
    const user = {
      id: seq++,
      username,
      email,
      password_hash: 'unused',
      role,
      plan_code: planCode,
      cloud_addon: cloudAddon,
      plan_purchased_at: null,
      must_change_password: false,
      created_at: new Date(),
    };
    users.push(user);
    const token = `tok_${username}_${crypto.randomBytes(8).toString('hex')}`;
    const tokenHash = crypto.createHash('sha256').update(token).digest('hex');
    sessions.push({
      id: seq++,
      user_id: user.id,
      token_hash: tokenHash,
      client_type: 'app',
      expires_at: new Date(Date.now() + 86_400_000),
    });
    return { user, token };
  }

  return {
    query,
    connect: async () => ({ query, release: () => {} }),
    end: async () => {},
    seedUser,
  };
}

function connectWs(wsUrl, token) {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(wsUrl, {
      headers: { Authorization: `Bearer ${token}`, 'X-RenNode-Client': 'desktop' },
    });
    const queue = [];
    const waiters = [];
    ws.on('message', (raw) => {
      const msg = JSON.parse(raw.toString('utf8'));
      if (waiters.length > 0) {
        const idx = waiters.findIndex((w) => !w.pred || w.pred(msg));
        if (idx >= 0) {
          const [w] = waiters.splice(idx, 1);
          w.resolve(msg);
          return;
        }
      }
      queue.push(msg);
    });
    ws.nextMsg = (pred = null, timeoutMs = 4000) => {
      const qi = queue.findIndex((m) => !pred || pred(m));
      if (qi >= 0) return Promise.resolve(queue.splice(qi, 1)[0]);
      return new Promise((res, rej) => {
        const timer = setTimeout(() => rej(new Error('WS message timeout')), timeoutMs);
        waiters.push({
          pred,
          resolve: (m) => {
            clearTimeout(timer);
            res(m);
          },
        });
      });
    };
    ws.on('open', () => resolve(ws));
    ws.on('error', reject);
  });
}

describe('Cloud Collaboration & Team Invitation Suite', () => {
  let pool;
  let storageDir;
  let server;
  let baseUrl;
  let wsUrl;
  let hub;
  let host;
  let teammate;
  let thirdUser;
  const adminKey = 'test_admin_key_12345';

  before(async () => {
    pool = createCollabMockPool();
    storageDir = await fs.mkdtemp(path.join(os.tmpdir(), 'rennode-collab-test-'));
    const storage = createLocalDiskStorage(storageDir);
    const { privateKey, publicKey } = crypto.generateKeyPairSync('ec', { namedCurve: 'prime256v1' });
    const cfg = loadConfig({
      NODE_ENV: 'test',
      ADMIN_API_KEY: adminKey,
      SESSION_SECRET: '0123456789abcdef0123456789abcdef',
      LICENSE_SIGNING_PRIVATE_KEY_PEM: privateKey.export({ type: 'pkcs8', format: 'pem' }),
      LICENSE_SIGNING_PUBLIC_KEY_PEM: publicKey.export({ type: 'spki', format: 'pem' }),
    });
    hub = createCollabHub({ pool, storage, cfg });
    const app = createApp({
      pool,
      cfg,
      mailer: { isConfigured: false },
      storage,
      collabHub: hub,
      disableRateLimit: true,
    });
    server = app.listen(0, '127.0.0.1');
    await new Promise((r) => server.once('listening', r));
    hub.attachToServer(server);
    const addr = server.address();
    baseUrl = `http://127.0.0.1:${addr.port}`;
    wsUrl = `ws://127.0.0.1:${addr.port}/ws/collab`;

    host = pool.seedUser({ username: 'host_creator', email: 'host@example.com' });
    teammate = pool.seedUser({ username: 'free_helper', email: 'helper@example.com' });
    thirdUser = pool.seedUser({ username: 'extra_guest', email: 'extra@example.com' });
  });

  after(async () => {
    await hub.close();
    server.closeAllConnections?.();
    await new Promise((r) => server.close(r));
    await fs.rm(storageDir, { recursive: true, force: true });
  });

  async function api(method, p, token, body) {
    const res = await fetch(`${baseUrl}${p}`, {
      method,
      headers: {
        'X-RenNode-Client': 'desktop',
        ...(token ? { Authorization: `Bearer ${token}` } : {}),
        ...(body !== undefined ? { 'Content-Type': 'application/json' } : {}),
      },
      body: body !== undefined ? JSON.stringify(body) : undefined,
    });
    const json = await res.json();
    return { status: res.status, json };
  }

  it('enforces cloud plan gating for hosting, allows admin grant, lets Free invitees accept via bell notification, syncs assets & merges live edits', async () => {
    // 1. Free user cannot host a cloud project
    const denyRes = await api('POST', '/api/collab/projects', host.token, {
      name: 'My Cloud VN',
      projectJson: { id: 'p1', name: 'My Cloud VN', nodes: [], edges: [], scripts: [] },
    });
    assert.equal(denyRes.status, 403);
    assert.equal(denyRes.json.code, 'CLOUD_PLAN_REQUIRED');

    // 2. Admin grants cloud_basic (max 2 members, 20GB)
    const grantRes = await fetch(`${baseUrl}/api/admin/cloud/grant`, {
      method: 'POST',
      headers: { 'X-Admin-Api-Key': adminKey, 'Content-Type': 'application/json' },
      body: JSON.stringify({ username: 'host_creator', cloudAddon: 'cloud_basic' }),
    });
    assert.equal(grantRes.status, 200);
    const grantJson = await grantRes.json();
    assert.equal(grantJson.user.cloudAddon, 'cloud_basic');

    // 3. Host creates cloud project
    const createRes = await api('POST', '/api/collab/projects', host.token, {
      id: 'proj_cloud_1',
      name: 'Shared VN',
      projectJson: {
        id: 'proj_cloud_1',
        name: 'Shared VN',
        scripts: [{ id: 's_main', title: 'Main', fileName: 'script.rpy' }],
        nodes: [{ id: 'n_start', type: 'start', scriptId: 's_main', position: { x: 100, y: 100 }, data: { labelName: 'start' } }],
        edges: [],
      },
    });
    assert.equal(createRes.status, 201);
    assert.equal(createRes.json.project.id, 'proj_cloud_1');

    let wsHost;
    let wsFree;
    try {
      // 4. Both users connect to realtime WebSocket BEFORE invitation is sent
      wsHost = await connectWs(wsUrl, host.token);
      wsFree = await connectWs(wsUrl, teammate.token);
      const helloH = await wsHost.nextMsg((m) => m.type === 'hello');
      const helloF = await wsFree.nextMsg((m) => m.type === 'hello');
      assert.equal(helloH.username, 'host_creator');
      assert.equal(helloF.username, 'free_helper');

      // 4-1. Nicknames: unique (case-insensitive), at most 20 characters, shown in WebSocket hello
      const nickOk = await api('POST', '/api/auth/nickname', host.token, { nickname: '  Host  Maker ' });
      assert.equal(nickOk.status, 200);
      assert.equal(nickOk.json.user.nickname, 'Host Maker');
      const nickDup = await api('POST', '/api/auth/nickname', teammate.token, { nickname: 'host maker' });
      assert.equal(nickDup.status, 409);
      assert.equal(nickDup.json.code, 'NICKNAME_EXISTS');
      const nickLong = await api('POST', '/api/auth/nickname', teammate.token, { nickname: '가'.repeat(21) });
      assert.equal(nickLong.status, 400);
      const nick20 = await api('POST', '/api/auth/nickname', teammate.token, { nickname: '가'.repeat(20) });
      assert.equal(nick20.status, 200);
      const meHost = await api('GET', '/api/auth/me', host.token);
      assert.equal(meHost.json.user.nickname, 'Host Maker');

      // 5. Host invites Free-plan teammate by username -> real-time notification arrives on wsFree!
      const invRes = await api('POST', '/api/collab/projects/proj_cloud_1/invitations', host.token, {
        username: 'free_helper',
      });
      assert.equal(invRes.status, 201);
      const invId = invRes.json.invitation.id;

      const pushedNotif = await wsFree.nextMsg((m) => m.type === 'notification');
      assert.equal(pushedNotif.notification.type, 'team_invite');
      assert.equal(pushedNotif.notification.payload.invitationId, invId);
      assert.equal(pushedNotif.notification.invitationStatus, 'pending');

      // 6. Second pending invite hits cloud_basic 2-member cap
      const capRes = await api('POST', '/api/collab/projects/proj_cloud_1/invitations', host.token, {
        username: 'extra_guest',
      });
      assert.equal(capRes.status, 403);
      assert.equal(capRes.json.code, 'MEMBER_LIMIT_REACHED');

      // 7. Free teammate fetches notifications & accepts invitation (no paid subscription required!)
      const notifList = await api('GET', '/api/collab/notifications', teammate.token);
      assert.equal(notifList.status, 200);
      assert.equal(notifList.json.unreadCount, 1);

      const accRes = await api('POST', `/api/collab/invitations/${invId}/accept`, teammate.token, {});
      assert.equal(accRes.status, 200);
      assert.equal(accRes.json.projectId, 'proj_cloud_1');

      const hostAck = await wsHost.nextMsg((m) => m.type === 'notification');
      assert.equal(hostAck.notification.type, 'invite_accepted');

      // 8. Free teammate fetches full project & exchanges binary asset via disk storage
      const fetched = await api('GET', '/api/collab/projects/proj_cloud_1', teammate.token);
      assert.equal(fetched.status, 200);
      assert.equal(fetched.json.members.length, 2);
      assert.equal(fetched.json.projectJson.nodes.length, 1);

      const dummyPng = Buffer.from([0x89, 0x50, 0x4e, 0x47, 1, 2, 3, 4]);
      const upRes = await fetch(`${baseUrl}/api/collab/projects/proj_cloud_1/assets?path=${encodeURIComponent('assets/bg/room.png')}`, {
        method: 'PUT',
        headers: {
          Authorization: `Bearer ${teammate.token}`,
          'X-RenNode-Client': 'desktop',
          'Content-Type': 'application/octet-stream',
        },
        body: dummyPng,
      });
      assert.equal(upRes.status, 200);

      const dlRes = await fetch(`${baseUrl}/api/collab/projects/proj_cloud_1/assets?path=${encodeURIComponent('assets/bg/room.png')}`, {
        headers: { Authorization: `Bearer ${host.token}` },
      });
      assert.equal(dlRes.status, 200);
      assert.deepEqual(Buffer.from(await dlRes.arrayBuffer()), dummyPng);

      // 9. Realtime room join, live cursor/Soft Lock presence, and conflict-free concurrent delta merge
      wsHost.send(JSON.stringify({ type: 'join', projectId: 'proj_cloud_1' }));
      const hRoom = await wsHost.nextMsg((m) => m.type === 'room_state');
      assert.equal(hRoom.peers.length, 0);
      assert.deepEqual(hRoom.features, ['patchPaths', 'signal'], 'room_state advertises path deltas and signals');

      wsFree.send(JSON.stringify({ type: 'join', projectId: 'proj_cloud_1' }));
      const fRoom = await wsFree.nextMsg((m) => m.type === 'room_state');
      assert.equal(fRoom.peers.length, 1);
      const peerJoined = await wsHost.nextMsg((m) => m.type === 'peer_joined');
      assert.equal(peerJoined.peer.username, 'free_helper');

      wsFree.send(
        JSON.stringify({
          type: 'presence',
          projectId: 'proj_cloud_1',
          tab: 'graph',
          scriptId: 's_main',
          cursorX: 320,
          cursorY: 210,
          cursorVX: 450.5,
          cursorVY: -120,
          hasCursor: true,
          selectedNodeId: 'n_start',
        }),
      );
      const pMsg = await wsHost.nextMsg((m) => m.type === 'presence');
      assert.equal(pMsg.peer.selectedNodeId, 'n_start');
      assert.equal(pMsg.peer.cursorX, 320);
      assert.equal(pMsg.peer.cursorVX, 450.5, 'pointer velocity is relayed for curve smoothing');
      assert.equal(pMsg.peer.cursorVY, -120);

      // An older sender without velocity clears it, so receivers estimate instead of reusing a stale one.
      wsFree.send(JSON.stringify({ type: 'presence', projectId: 'proj_cloud_1', cursorX: 330, cursorY: 212, hasCursor: true }));
      const pOld = await wsHost.nextMsg((m) => m.type === 'presence' && m.peer.cursorX === 330);
      assert.equal(pOld.peer.cursorVX, undefined);
      assert.equal(pOld.peer.cursorVY, undefined);

      // A nickname change while connected reaches teammates without reconnecting.
      const renamed = await api('POST', '/api/auth/nickname', teammate.token, { nickname: 'Live Name' });
      assert.equal(renamed.status, 200);
      const nickMsg = await wsHost.nextMsg((m) => m.type === 'presence' && m.peer.nickname === 'Live Name');
      assert.equal(nickMsg.peer.username, 'free_helper');
      assert.equal(nickMsg.peer.selectedNodeId, 'n_start', 'the rest of the presence is kept');

      // Both host and free teammate simultaneously add different nodes via `op`
      wsHost.send(
        JSON.stringify({
          type: 'op',
          projectId: 'proj_cloud_1',
          opId: 'op_h1',
          changes: {
            upsertNodes: [{ id: 'n_host', type: 'dialogue', scriptId: 's_main', position: { x: 400, y: 100 }, data: { text: 'Hi' } }],
          },
        }),
      );
      wsFree.send(
        JSON.stringify({
          type: 'op',
          projectId: 'proj_cloud_1',
          opId: 'op_f1',
          changes: {
            upsertNodes: [{ id: 'n_free', type: 'dialogue', scriptId: 's_main', position: { x: 400, y: 260 }, data: { text: 'Hello' } }],
          },
        }),
      );

      const fApplied = await wsFree.nextMsg((m) => m.type === 'op_applied');
      const hApplied = await wsHost.nextMsg((m) => m.type === 'op_applied');
      assert.equal(fApplied.changes.upsertNodes[0].id, 'n_host');
      assert.equal(hApplied.changes.upsertNodes[0].id, 'n_free');

      // Fine-grained path merge: two people drag different GUI layers of the same preset at once
      wsHost.send(
        JSON.stringify({
          type: 'op',
          projectId: 'proj_cloud_1',
          opId: 'op_h2',
          changes: { patchSections: { uiPresets: [{ id: 'p1', title: { layers: [{ id: 'a', x: 0 }, { id: 'b', x: 0 }] } }] } },
        }),
      );
      await wsFree.nextMsg((m) => m.type === 'op_applied');
      wsHost.send(
        JSON.stringify({
          type: 'op',
          projectId: 'proj_cloud_1',
          opId: 'op_h3',
          changes: { patchPaths: [{ p: ['uiPresets', { id: 'p1' }, 'title', 'layers', { id: 'a' }, 'x'], v: 0.25 }] },
        }),
      );
      wsFree.send(
        JSON.stringify({
          type: 'op',
          projectId: 'proj_cloud_1',
          opId: 'op_f3',
          changes: {
            patchPaths: [
              { p: ['uiPresets', { id: 'p1' }, 'title', 'layers', { id: 'b' }, 'x'], v: 0.75 },
              { p: ['uiPresets', { id: 'missing' }, 'title'], v: 'skipped' },
              { p: ['__proto__', 'polluted'], v: true },
            ],
          },
        }),
      );
      await wsHost.nextMsg((m) => m.type === 'op_applied' && Array.isArray(m.changes.patchPaths));
      await wsFree.nextMsg((m) => m.type === 'op_applied' && Array.isArray(m.changes.patchPaths));
      assert.equal({}.polluted, undefined);

      // Transient signals: a targeted summon reaches only its recipient, unknown kinds are dropped
      wsHost.send(JSON.stringify({ type: 'signal', projectId: 'proj_cloud_1', kind: 'bogus', payload: {} }));
      wsHost.send(
        JSON.stringify({
          type: 'signal',
          projectId: 'proj_cloud_1',
          kind: 'summon',
          toUserId: teammate.user.id,
          payload: { tab: 'gui', guiPresetId: 'p1', guiScreen: 'title' },
        }),
      );
      const sig = await wsFree.nextMsg((m) => m.type === 'signal');
      assert.equal(sig.kind, 'summon');
      assert.equal(sig.fromUserId, host.user.id);
      assert.equal(sig.payload.guiScreen, 'title');

      wsHost.close();
      wsFree.close();
      wsHost = null;
      wsFree = null;
      await new Promise((r) => setTimeout(r, 120));

      const finalFetch = await api('GET', '/api/collab/projects/proj_cloud_1', host.token);
      assert.equal(finalFetch.status, 200);
      const ids = finalFetch.json.projectJson.nodes.map((n) => n.id).sort();
      assert.deepEqual(ids, ['n_free', 'n_host', 'n_start']);
      const layers = finalFetch.json.projectJson.uiPresets[0].title.layers;
      assert.deepEqual(
        layers.map((l) => [l.id, l.x]),
        [
          ['a', 0.25],
          ['b', 0.75],
        ],
      );

      // 10. Teammate leaves, then host invites thirdUser who declines
      const leaveRes = await api('DELETE', `/api/collab/projects/proj_cloud_1/members/${teammate.user.id}`, teammate.token);
      assert.equal(leaveRes.status, 200);

      const inv3 = await api('POST', '/api/collab/projects/proj_cloud_1/invitations', host.token, { username: 'extra_guest' });
      assert.equal(inv3.status, 201);
      const decRes = await api('POST', `/api/collab/invitations/${inv3.json.invitation.id}/decline`, thirdUser.token, {});
      assert.equal(decRes.status, 200);
    } finally {
      wsHost?.close();
      wsFree?.close();
    }
  });
});

// Rate limiting stays ON here: the desktop app's bursts of collab requests must not be refused.
describe('Cloud asset sync & collab request limits', () => {
  let pool;
  let storageDir;
  let server;
  let baseUrl;
  let wsUrl;
  let hub;
  let host;
  let mate;
  let outsider;

  before(async () => {
    pool = createCollabMockPool();
    storageDir = await fs.mkdtemp(path.join(os.tmpdir(), 'rennode-collab-assets-'));
    const storage = createLocalDiskStorage(storageDir);
    const { privateKey, publicKey } = crypto.generateKeyPairSync('ec', { namedCurve: 'prime256v1' });
    const cfg = loadConfig({
      NODE_ENV: 'test',
      SESSION_SECRET: '0123456789abcdef0123456789abcdef',
      LICENSE_SIGNING_PRIVATE_KEY_PEM: privateKey.export({ type: 'pkcs8', format: 'pem' }),
      LICENSE_SIGNING_PUBLIC_KEY_PEM: publicKey.export({ type: 'spki', format: 'pem' }),
    });
    hub = createCollabHub({ pool, storage, cfg });
    const app = createApp({ pool, cfg, mailer: { isConfigured: false }, storage, collabHub: hub });
    server = app.listen(0, '127.0.0.1');
    await new Promise((r) => server.once('listening', r));
    hub.attachToServer(server);
    const addr = server.address();
    baseUrl = `http://127.0.0.1:${addr.port}`;
    wsUrl = `ws://127.0.0.1:${addr.port}/ws/collab`;

    host = pool.seedUser({ username: 'asset_host', email: 'ah@example.com', cloudAddon: 'cloud_team' });
    mate = pool.seedUser({ username: 'asset_mate', email: 'am@example.com' });
    outsider = pool.seedUser({ username: 'asset_outsider', email: 'ao@example.com' });
  });

  after(async () => {
    await hub.close();
    server.closeAllConnections?.();
    await new Promise((r) => server.close(r));
    await fs.rm(storageDir, { recursive: true, force: true });
  });

  async function api(method, p, token, body) {
    const res = await fetch(`${baseUrl}${p}`, {
      method,
      headers: {
        'X-RenNode-Client': 'desktop',
        ...(token ? { Authorization: `Bearer ${token}` } : {}),
        ...(body !== undefined ? { 'Content-Type': 'application/json' } : {}),
      },
      body: body !== undefined ? JSON.stringify(body) : undefined,
    });
    return { status: res.status, json: await res.json() };
  }

  // Same encoding as the desktop client's UrlEncode: every byte but unreserved characters and '/'.
  const assetUrl = (rel) => `${baseUrl}/api/collab/projects/proj_assets/assets?path=${rel.split('/').map(encodeURIComponent).join('/')}`;

  async function upload(token, rel, bytes) {
    const res = await fetch(assetUrl(rel), {
      method: 'PUT',
      headers: { Authorization: `Bearer ${token}`, 'X-RenNode-Client': 'desktop', 'Content-Type': 'application/octet-stream' },
      body: bytes,
    });
    return { status: res.status, json: await res.json() };
  }

  async function download(token, rel) {
    const res = await fetch(assetUrl(rel), { headers: { Authorization: `Bearer ${token}`, 'X-RenNode-Client': 'desktop' } });
    return { status: res.status, bytes: Buffer.from(await res.arrayBuffer()) };
  }

  it('announces uploads to every room member, lists them for catch-up, and serves the same bytes', async () => {
    const created = await api('POST', '/api/collab/projects', host.token, {
      id: 'proj_assets',
      name: 'Asset VN',
      projectJson: { id: 'proj_assets', name: 'Asset VN', nodes: [], edges: [], scripts: [], backgrounds: [] },
    });
    assert.equal(created.status, 201);
    const inv = await api('POST', '/api/collab/projects/proj_assets/invitations', host.token, { username: 'asset_mate' });
    assert.equal(inv.status, 201);
    const acc = await api('POST', `/api/collab/invitations/${inv.json.invitation.id}/accept`, mate.token, {});
    assert.equal(acc.status, 200);

    let wsHost;
    let wsMate;
    try {
      wsHost = await connectWs(wsUrl, host.token);
      wsMate = await connectWs(wsUrl, mate.token);
      wsHost.send(JSON.stringify({ type: 'join', projectId: 'proj_assets' }));
      await wsHost.nextMsg((m) => m.type === 'room_state');
      wsMate.send(JSON.stringify({ type: 'join', projectId: 'proj_assets' }));
      await wsMate.nextMsg((m) => m.type === 'room_state');

      // The teammate registers an image with a Korean file name.
      const rel = 'assets/characters/아리_기쁨.png';
      const png = Buffer.from([0x89, 0x50, 0x4e, 0x47, 9, 8, 7, 6, 5]);
      const sha = crypto.createHash('sha256').update(png).digest('hex');
      const up = await upload(mate.token, rel, png);
      assert.equal(up.status, 200);
      assert.equal(up.json.relPath, rel);
      assert.equal(up.json.sha256, sha, 'upload reports the stored hash (the client records it)');

      // Live: the host is told which file arrived and its hash; the uploader gets the same event.
      const hostEvent = await wsHost.nextMsg((m) => m.type === 'asset_updated');
      assert.equal(hostEvent.projectId, 'proj_assets');
      assert.equal(hostEvent.relPath, rel);
      assert.equal(hostEvent.sha256, sha);
      assert.equal(hostEvent.senderUserId, mate.user.id);
      const mateEvent = await wsMate.nextMsg((m) => m.type === 'asset_updated');
      assert.equal(mateEvent.relPath, rel);

      // Catch-up (open / rejoin / export): the project detail lists every stored file with its hash.
      const detail = await api('GET', '/api/collab/projects/proj_assets', host.token);
      assert.equal(detail.status, 200);
      assert.deepEqual(
        detail.json.assets.map((a) => [a.relPath, a.sha256]),
        [[rel, sha]],
      );
      const dl = await download(host.token, rel);
      assert.equal(dl.status, 200);
      assert.deepEqual(dl.bytes, png);

      // Same content again is deduplicated and not re-announced: the next event is for the next file.
      const again = await upload(mate.token, rel, png);
      assert.equal(again.status, 200);
      assert.equal(again.json.deduplicated, true);
      const bg = Buffer.from('second file');
      assert.equal((await upload(host.token, 'assets/bg/room.png', bg)).status, 200);
      const next = await wsMate.nextMsg((m) => m.type === 'asset_updated');
      assert.equal(next.relPath, 'assets/bg/room.png');
      assert.equal(next.senderUserId, host.user.id);

      // A file nobody uploaded is a clean 404 (the client retries on its announcement); paths are confined.
      assert.equal((await download(host.token, 'assets/bg/missing.png')).status, 404);
      assert.equal((await download(host.token, 'assets/../secret.txt')).status, 400);
      assert.equal((await download(outsider.token, rel)).status, 404, 'non-members cannot read assets');
    } finally {
      wsHost?.close();
      wsMate?.close();
    }
  });

  it('lets a signed-in user burst list requests, limits per user, and keeps the global limit elsewhere', async () => {
    // Notification list and joined-projects list, opened repeatedly: far beyond the old shared 120/min.
    for (let i = 0; i < 200; i += 1) {
      const p = i % 2 === 0 ? '/api/collab/notifications' : '/api/collab/status';
      const r = await api('GET', p, mate.token);
      assert.equal(r.status, 200, `request ${i + 1} to ${p} was refused`);
    }

    // The per-user read budget still ends somewhere, and it is per user: another account on the same
    // address is unaffected.
    let limited = null;
    for (let i = 0; i < 700 && !limited; i += 1) {
      const r = await api('GET', '/api/collab/notifications', mate.token);
      if (r.status === 429) limited = r;
    }
    assert.ok(limited, 'per-user read limit applies');
    assert.equal(limited.json.code, 'RATE_LIMITED');
    assert.equal((await api('GET', '/api/collab/notifications', host.token)).status, 200);

    // Non-collab API routes keep the strict shared per-address limit.
    let authLimited = false;
    for (let i = 0; i < 130 && !authLimited; i += 1) {
      const r = await api('GET', '/api/auth/me', host.token);
      if (r.status === 429) authLimited = true;
    }
    assert.ok(authLimited, 'global /api limiter still applies outside /api/collab');
  });
});
