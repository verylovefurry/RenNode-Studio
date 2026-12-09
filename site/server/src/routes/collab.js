import crypto from 'node:crypto';
import express from 'express';
import rateLimit from 'express-rate-limit';
import { z } from 'zod';
import { getCloudEntitlement } from '../cloudPlan.js';
import { writeAudit } from '../db.js';
import { createRequireAuth, getClientIp, noStore } from '../middleware.js';

export const RATE_LIMITED_BODY = { error: '요청이 너무 많습니다. 잠시 후 다시 시도해 주세요.', code: 'RATE_LIMITED' };

// Signed-in collab traffic is limited per user, not per address: list/status/notification reads and
// asset downloads come in bursts when a project opens, and teammates often share one public IP.
export const COLLAB_READ_LIMIT_PER_MIN = 600;
export const COLLAB_WRITE_LIMIT_PER_MIN = 300;
// Per-address backstop applied before authentication (see app.js): bounds token-guessing floods.
export const COLLAB_IP_LIMIT_PER_MIN = 1800;

const CreateProjectSchema = z.object({
  id: z
    .string()
    .trim()
    .regex(/^[a-zA-Z0-9_-]{4,64}$/, '프로젝트 ID 형식이 올바르지 않습니다.')
    .optional(),
  name: z.string().trim().min(1, '프로젝트 이름을 입력해 주세요.').max(120),
  projectJson: z.record(z.string(), z.any()),
});

const SnapshotSchema = z.object({
  baseRevision: z.number().int().nonnegative().optional(),
  projectJson: z.record(z.string(), z.any()),
});

const InviteSchema = z.object({
  username: z.string().trim().toLowerCase().min(1, '초대할 사용자 아이디를 입력해 주세요.').max(32),
});

const ReadNotifSchema = z.object({
  ids: z.array(z.number().int().positive()).max(100).optional(),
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

function normalizeAssetRelPath(raw) {
  const rel = String(raw || '').trim().replace(/\\/g, '/').replace(/^\/+/, '');
  if (!rel || rel.length > 260) return '';
  if (!rel.startsWith('assets/')) return '';
  if (rel.includes('\0')) return '';
  for (const seg of rel.split('/')) {
    if (!seg || seg === '.' || seg === '..') return '';
  }
  return rel;
}

function snapshotStorageKey(projectId) {
  return `projects/${projectId}/snapshot.json`;
}

function assetStorageKey(projectId, relPath) {
  return `projects/${projectId}/${relPath}`;
}

// "Minong(dls1244)" when a nickname is set, otherwise the user ID alone.
function displayName(user) {
  return user?.nickname ? `${user.nickname}(${user.username})` : user?.username || '';
}

export function createCollabRouter({ pool, cfg, storage, hub, disableRateLimit = false }) {
  const router = express.Router();
  router.use(noStore);
  const requireAuth = createRequireAuth(pool, cfg);
  router.use(requireAuth);
  if (!disableRateLimit) {
    const perUser = (max, skip) =>
      rateLimit({
        windowMs: 60 * 1000,
        max,
        standardHeaders: true,
        legacyHeaders: false,
        keyGenerator: (req) => `user:${req.user.id}`,
        skip,
        message: RATE_LIMITED_BODY,
      });
    const isRead = (req) => req.method === 'GET' || req.method === 'HEAD';
    router.use(perUser(COLLAB_READ_LIMIT_PER_MIN, (req) => !isRead(req)));
    router.use(perUser(COLLAB_WRITE_LIMIT_PER_MIN, isRead));
  }

  const jsonLarge = express.json({ limit: '25mb' });
  const rawBinary = express.raw({ type: 'application/octet-stream', limit: '50mb' });

  async function requireMembership(projectId, userId) {
    const res = await pool.query(
      `SELECT cp.id, cp.owner_user_id, cp.name, cp.revision, cp.storage_bytes, cp.snapshot_path, cp.created_at, cp.updated_at,
              m.role AS my_role,
              owner_u.username AS owner_username, owner_u.nickname AS owner_nickname, owner_u.role AS owner_role, owner_u.cloud_addon AS owner_cloud_addon
         FROM cloud_project_members m
         JOIN cloud_projects cp ON cp.id = m.project_id
         JOIN users owner_u ON owner_u.id = cp.owner_user_id
        WHERE m.project_id = $1 AND m.user_id = $2
        LIMIT 1`,
      [projectId, userId],
    );
    return res.rows[0] || null;
  }

  async function computeOwnerUsedStorage(ownerUserId) {
    const res = await pool.query(
      'SELECT COALESCE(SUM(storage_bytes), 0)::bigint AS total FROM cloud_projects WHERE owner_user_id = $1',
      [ownerUserId],
    );
    return Number(res.rows[0]?.total || 0);
  }

  // 1. 클라우드 상태 · 보유/참여 프로젝트 목록 · 안 읽은 알림 수 조회
  router.get('/status', async (req, res, next) => {
    try {
      const ent = getCloudEntitlement(req.user);
      const usedStorageBytes = await computeOwnerUsedStorage(req.user.id);

      const projRes = await pool.query(
        `SELECT cp.id, cp.name, cp.revision, cp.storage_bytes, cp.updated_at, cp.created_at,
                m.role, owner_u.username AS owner_username, owner_u.nickname AS owner_nickname,
                (SELECT COUNT(*)::int FROM cloud_project_members cm WHERE cm.project_id = cp.id) AS member_count
           FROM cloud_project_members m
           JOIN cloud_projects cp ON cp.id = m.project_id
           JOIN users owner_u ON owner_u.id = cp.owner_user_id
          WHERE m.user_id = $1
          ORDER BY cp.updated_at DESC`,
        [req.user.id],
      );

      const projects = projRes.rows.map((r) => ({
        id: r.id,
        name: r.name,
        role: r.role,
        ownerUsername: r.owner_username,
        ownerNickname: r.owner_nickname || null,
        revision: Number(r.revision || 1),
        storageBytes: Number(r.storage_bytes || 0),
        memberCount: Number(r.member_count || 1),
        onlineCount: hub ? hub.getOnlineUsers(r.id).length : 0,
        updatedAt: r.updated_at,
      }));

      const notifRes = await pool.query(
        'SELECT COUNT(*)::int AS cnt FROM notifications WHERE user_id = $1 AND is_read = FALSE',
        [req.user.id],
      );

      return res.json({
        ok: true,
        entitlement: {
          ...ent,
          usedStorageBytes,
        },
        projects,
        unreadNotifications: Number(notifRes.rows[0]?.cnt || 0),
      });
    } catch (err) {
      return next(err);
    }
  });

  // 2. 새 클라우드 프로젝트 생성 (호스트 구독 플랜 필요)
  router.post('/projects', jsonLarge, async (req, res, next) => {
    try {
      const ent = getCloudEntitlement(req.user);
      if (!ent.canHostCloud) {
        return res.status(403).json({
          error: '클라우드 프로젝트 생성 및 호스팅에는 Cloud Basic 또는 Cloud Team 플랜이 필요합니다. (초대받은 프로젝트는 무료로 참여 가능)',
          code: 'CLOUD_PLAN_REQUIRED',
        });
      }

      const data = parseBody(CreateProjectSchema, req.body, res);
      if (!data) return;

      const projectId = data.id || `cloud_${crypto.randomBytes(6).toString('hex')}`;
      const dup = await pool.query('SELECT id FROM cloud_projects WHERE id = $1 LIMIT 1', [projectId]);
      if (dup.rows.length > 0) {
        return res.status(409).json({ error: '이미 존재하는 클라우드 프로젝트 ID입니다.', code: 'PROJECT_EXISTS' });
      }

      const doc = { ...data.projectJson, id: data.projectJson.id || projectId, name: data.name };
      const buf = Buffer.from(JSON.stringify(doc), 'utf8');
      const used = await computeOwnerUsedStorage(req.user.id);
      if (used + buf.length > ent.maxStorageBytes) {
        return res.status(413).json({ error: '클라우드 저장 용량 한도를 초과했습니다.', code: 'STORAGE_QUOTA_EXCEEDED' });
      }

      const snapPath = snapshotStorageKey(projectId);
      await storage.putBytes(snapPath, buf);

      const client = await pool.connect();
      try {
        await client.query('BEGIN');
        await client.query(
          `INSERT INTO cloud_projects (id, owner_user_id, name, revision, storage_bytes, snapshot_path)
           VALUES ($1, $2, $3, 1, $4, $5)`,
          [projectId, req.user.id, data.name, buf.length, snapPath],
        );
        await client.query(
          `INSERT INTO cloud_project_members (project_id, user_id, role)
           VALUES ($1, $2, 'owner')`,
          [projectId, req.user.id],
        );
        await client.query('COMMIT');
      } catch (err) {
        await client.query('ROLLBACK').catch(() => {});
        await storage.deletePrefix(`projects/${projectId}`).catch(() => {});
        throw err;
      } finally {
        client.release();
      }

      await writeAudit(pool, {
        userId: req.user.id,
        event: 'cloud_project_create',
        ip: getClientIp(req),
        detail: { projectId, bytes: buf.length },
      });

      return res.status(201).json({
        ok: true,
        project: {
          id: projectId,
          name: data.name,
          role: 'owner',
          ownerUsername: req.user.username,
          revision: 1,
          storageBytes: buf.length,
        },
      });
    } catch (err) {
      return next(err);
    }
  });

  // 3. 클라우드 프로젝트 상세 · 멤버 · 대기 중 초대 · 에셋 목록 · 스냅샷 조회 (무료 초대 멤버 허용)
  router.get('/projects/:projectId', async (req, res, next) => {
    try {
      const row = await requireMembership(req.params.projectId, req.user.id);
      if (!row) {
        return res.status(404).json({ error: '클라우드 프로젝트를 찾을 수 없거나 접근 권한이 없습니다.', code: 'NOT_FOUND' });
      }

      const memRes = await pool.query(
        `SELECT m.user_id, m.role, m.joined_at, u.username, u.nickname, u.plan_code
           FROM cloud_project_members m
           JOIN users u ON u.id = m.user_id
          WHERE m.project_id = $1
          ORDER BY CASE WHEN m.role = 'owner' THEN 0 ELSE 1 END, m.joined_at ASC`,
        [row.id],
      );
      const onlineIds = new Set((hub ? hub.getOnlineUsers(row.id) : []).map((u) => Number(u.userId)));
      const members = memRes.rows.map((m) => ({
        userId: Number(m.user_id),
        username: m.username,
        nickname: m.nickname || null,
        role: m.role,
        online: onlineIds.has(Number(m.user_id)),
        joinedAt: m.joined_at,
      }));

      let pendingInvitations = [];
      if (row.my_role === 'owner') {
        const invRes = await pool.query(
          `SELECT pi.id, pi.invitee_user_id, u.username AS invitee_username, u.nickname AS invitee_nickname, pi.status, pi.created_at
             FROM project_invitations pi
             JOIN users u ON u.id = pi.invitee_user_id
            WHERE pi.project_id = $1 AND pi.status = 'pending'
            ORDER BY pi.created_at DESC`,
          [row.id],
        );
        pendingInvitations = invRes.rows.map((r) => ({
          id: Number(r.id),
          inviteeUserId: Number(r.invitee_user_id),
          inviteeUsername: r.invitee_username,
          inviteeNickname: r.invitee_nickname || null,
          status: r.status,
          createdAt: r.created_at,
        }));
      }

      const assetRes = await pool.query(
        'SELECT rel_path, sha256, size_bytes, updated_at FROM cloud_project_assets WHERE project_id = $1 ORDER BY rel_path ASC',
        [row.id],
      );
      const assets = assetRes.rows.map((a) => ({
        relPath: a.rel_path,
        sha256: a.sha256,
        sizeBytes: Number(a.size_bytes || 0),
        updatedAt: a.updated_at,
      }));

      const projectJson = await storage.getJson(row.snapshot_path);
      const ownerEnt = getCloudEntitlement({ role: row.owner_role, cloud_addon: row.owner_cloud_addon });

      return res.json({
        ok: true,
        project: {
          id: row.id,
          name: row.name,
          role: row.my_role,
          ownerUsername: row.owner_username,
          ownerNickname: row.owner_nickname || null,
          maxMembers: Math.max(2, ownerEnt.maxMembers),
          revision: Number(row.revision || 1),
          storageBytes: Number(row.storage_bytes || 0),
          updatedAt: row.updated_at,
        },
        members,
        pendingInvitations,
        assets,
        projectJson,
      });
    } catch (err) {
      return next(err);
    }
  });

  // 4. 스냅샷 전체 저장 (REST 동기화 / 초기 업로드)
  router.put('/projects/:projectId/snapshot', jsonLarge, async (req, res, next) => {
    try {
      const row = await requireMembership(req.params.projectId, req.user.id);
      if (!row) {
        return res.status(404).json({ error: '클라우드 프로젝트를 찾을 수 없거나 접근 권한이 없습니다.', code: 'NOT_FOUND' });
      }
      const data = parseBody(SnapshotSchema, req.body, res);
      if (!data) return;

      const ownerEnt = getCloudEntitlement({ role: row.owner_role, cloud_addon: row.owner_cloud_addon });
      const buf = Buffer.from(JSON.stringify(data.projectJson), 'utf8');
      const assetSumRes = await pool.query(
        'SELECT COALESCE(SUM(size_bytes), 0)::bigint AS total FROM cloud_project_assets WHERE project_id = $1',
        [row.id],
      );
      const assetBytes = Number(assetSumRes.rows[0]?.total || 0);
      const otherUsed = (await computeOwnerUsedStorage(row.owner_user_id)) - Number(row.storage_bytes || 0);
      if (ownerEnt.maxStorageBytes > 0 && otherUsed + buf.length + assetBytes > ownerEnt.maxStorageBytes) {
        return res.status(413).json({ error: '방장의 클라우드 저장 용량 한도를 초과했습니다.', code: 'STORAGE_QUOTA_EXCEEDED' });
      }

      await storage.putBytes(row.snapshot_path, buf);
      const nextName = String(data.projectJson.name || row.name || 'Untitled').slice(0, 120);
      const totalBytes = buf.length + assetBytes;
      const upd = await pool.query(
        `UPDATE cloud_projects
            SET revision = revision + 1, name = $2, storage_bytes = $3, updated_at = NOW()
          WHERE id = $1
          RETURNING revision`,
        [row.id, nextName, totalBytes],
      );
      const newRevision = Number(upd.rows[0]?.revision || Number(row.revision) + 1);
      if (hub) await hub.syncSnapshotFromRest(row.id, data.projectJson, newRevision);

      return res.json({ ok: true, revision: newRevision, storageBytes: totalBytes });
    } catch (err) {
      return next(err);
    }
  });

  // 5. 클라우드 프로젝트 삭제 (방장 전용)
  router.delete('/projects/:projectId', async (req, res, next) => {
    try {
      const row = await requireMembership(req.params.projectId, req.user.id);
      if (!row) return res.status(404).json({ error: '클라우드 프로젝트를 찾을 수 없습니다.', code: 'NOT_FOUND' });
      if (row.my_role !== 'owner') {
        return res.status(403).json({ error: '방장만 클라우드 프로젝트를 삭제할 수 있습니다.', code: 'FORBIDDEN' });
      }
      if (hub) await hub.closeProjectRoom(row.id);
      await pool.query('DELETE FROM cloud_projects WHERE id = $1', [row.id]);
      await storage.deletePrefix(`projects/${row.id}`).catch(() => {});
      return res.json({ ok: true });
    } catch (err) {
      return next(err);
    }
  });

  // 6. 에셋 바이너리 업로드 (?path=assets/...)
  router.put('/projects/:projectId/assets', rawBinary, async (req, res, next) => {
    try {
      const row = await requireMembership(req.params.projectId, req.user.id);
      if (!row) return res.status(404).json({ error: '권한이 없습니다.', code: 'NOT_FOUND' });
      const relPath = normalizeAssetRelPath(req.query.path);
      if (!relPath) {
        return res.status(400).json({ error: '올바른 에셋 경로(assets/...)가 아닙니다.', code: 'INVALID_ASSET_PATH' });
      }
      const buf = Buffer.isBuffer(req.body) ? req.body : Buffer.alloc(0);
      const sha256 = crypto.createHash('sha256').update(buf).digest('hex');

      const existing = await pool.query(
        'SELECT size_bytes, sha256 FROM cloud_project_assets WHERE project_id = $1 AND rel_path = $2 LIMIT 1',
        [row.id, relPath],
      );
      if (existing.rows[0] && existing.rows[0].sha256 === sha256) {
        return res.json({ ok: true, relPath, sha256, sizeBytes: Number(existing.rows[0].size_bytes), deduplicated: true });
      }

      const oldSize = Number(existing.rows[0]?.size_bytes || 0);
      const ownerEnt = getCloudEntitlement({ role: row.owner_role, cloud_addon: row.owner_cloud_addon });
      const ownerUsed = await computeOwnerUsedStorage(row.owner_user_id);
      if (ownerEnt.maxStorageBytes > 0 && ownerUsed - oldSize + buf.length > ownerEnt.maxStorageBytes) {
        return res.status(413).json({ error: '클라우드 저장 용량 한도를 초과했습니다.', code: 'STORAGE_QUOTA_EXCEEDED' });
      }

      await storage.putBytes(assetStorageKey(row.id, relPath), buf);
      await pool.query(
        `INSERT INTO cloud_project_assets (project_id, rel_path, sha256, size_bytes, updated_by, updated_at)
         VALUES ($1, $2, $3, $4, $5, NOW())
         ON CONFLICT (project_id, rel_path)
         DO UPDATE SET sha256 = EXCLUDED.sha256, size_bytes = EXCLUDED.size_bytes, updated_by = EXCLUDED.updated_by, updated_at = NOW()`,
        [row.id, relPath, sha256, buf.length, req.user.id],
      );
      await pool.query(
        'UPDATE cloud_projects SET storage_bytes = GREATEST(0, storage_bytes - $2 + $3), updated_at = NOW() WHERE id = $1',
        [row.id, oldSize, buf.length],
      );

      if (hub) {
        hub.broadcastToProject(row.id, {
          type: 'asset_updated',
          projectId: row.id,
          relPath,
          sha256,
          sizeBytes: buf.length,
          senderUserId: req.user.id,
        });
      }

      return res.json({ ok: true, relPath, sha256, sizeBytes: buf.length });
    } catch (err) {
      return next(err);
    }
  });

  // 7. 에셋 바이너리 다운로드 (?path=assets/...)
  router.get('/projects/:projectId/assets', async (req, res, next) => {
    try {
      const row = await requireMembership(req.params.projectId, req.user.id);
      if (!row) return res.status(404).json({ error: '권한이 없습니다.', code: 'NOT_FOUND' });
      const relPath = normalizeAssetRelPath(req.query.path);
      if (!relPath) {
        return res.status(400).json({ error: '올바른 에셋 경로(assets/...)가 아닙니다.', code: 'INVALID_ASSET_PATH' });
      }
      const bytes = await storage.getBytes(assetStorageKey(row.id, relPath));
      if (!bytes) {
        return res.status(404).json({ error: '에셋 파일을 찾을 수 없습니다.', code: 'NOT_FOUND' });
      }
      res.setHeader('Content-Type', 'application/octet-stream');
      return res.send(bytes);
    } catch (err) {
      return next(err);
    }
  });

  // 8. 팀원 초대 (방장 전용, 사용자 아이디 입력 → 초대받은 사람 앱 알림으로 즉시 전송, 무료 플랜 초대 허용)
  router.post('/projects/:projectId/invitations', jsonLarge, async (req, res, next) => {
    try {
      const row = await requireMembership(req.params.projectId, req.user.id);
      if (!row) return res.status(404).json({ error: '클라우드 프로젝트를 찾을 수 없습니다.', code: 'NOT_FOUND' });
      if (row.my_role !== 'owner') {
        return res.status(403).json({ error: '방장만 팀원을 초대할 수 있습니다.', code: 'FORBIDDEN' });
      }

      const data = parseBody(InviteSchema, req.body, res);
      if (!data) return;

      const ent = getCloudEntitlement(req.user);
      if (!ent.canHostCloud) {
        return res.status(403).json({ error: '팀원 초대에는 방장의 클라우드 플랜이 필요합니다.', code: 'CLOUD_PLAN_REQUIRED' });
      }

      const targetRes = await pool.query(
        'SELECT id, username FROM users WHERE LOWER(username) = LOWER($1) LIMIT 1',
        [data.username],
      );
      const invitee = targetRes.rows[0];
      if (!invitee) {
        return res.status(404).json({ error: '해당 아이디의 사용자를 찾을 수 없습니다.', code: 'USER_NOT_FOUND' });
      }
      if (Number(invitee.id) === Number(req.user.id)) {
        return res.status(400).json({ error: '자기 자신은 초대할 수 없습니다.', code: 'CANNOT_INVITE_SELF' });
      }

      const alreadyMember = await pool.query(
        'SELECT 1 FROM cloud_project_members WHERE project_id = $1 AND user_id = $2 LIMIT 1',
        [row.id, invitee.id],
      );
      if (alreadyMember.rows.length > 0) {
        return res.status(409).json({ error: '이미 프로젝트에 참여 중인 팀원입니다.', code: 'ALREADY_MEMBER' });
      }

      const dupPending = await pool.query(
        "SELECT id FROM project_invitations WHERE project_id = $1 AND invitee_user_id = $2 AND status = 'pending' LIMIT 1",
        [row.id, invitee.id],
      );
      if (dupPending.rows.length > 0) {
        return res.status(409).json({ error: '이미 수락 대기 중인 초대가 있습니다.', code: 'ALREADY_INVITED' });
      }

      const memCntRes = await pool.query('SELECT COUNT(*)::int AS cnt FROM cloud_project_members WHERE project_id = $1', [row.id]);
      const pendCntRes = await pool.query(
        "SELECT COUNT(*)::int AS cnt FROM project_invitations WHERE project_id = $1 AND status = 'pending'",
        [row.id],
      );
      const usedSlots = Number(memCntRes.rows[0]?.cnt || 1) + Number(pendCntRes.rows[0]?.cnt || 0);
      if (usedSlots >= ent.maxMembers) {
        return res.status(403).json({
          error: `현재 플랜의 최대 협업 인원(${ent.maxMembers}명)에 도달했습니다.`,
          code: 'MEMBER_LIMIT_REACHED',
        });
      }

      const invIns = await pool.query(
        `INSERT INTO project_invitations (project_id, inviter_user_id, invitee_user_id, status)
         VALUES ($1, $2, $3, 'pending')
         RETURNING id, project_id, status, created_at`,
        [row.id, req.user.id, invitee.id],
      );
      const invitation = invIns.rows[0];

      const payload = {
        invitationId: Number(invitation.id),
        projectId: row.id,
        projectName: row.name,
        inviterUserId: Number(req.user.id),
        inviterUsername: req.user.username,
        inviterNickname: req.user.nickname || null,
      };
      const title = '팀 협업 초대';
      const body = `${displayName(req.user)}님이 '${row.name}' 클라우드 프로젝트에 초대했습니다.`;

      const notifIns = await pool.query(
        `INSERT INTO notifications (user_id, type, title, body, payload, is_read)
         VALUES ($1, 'team_invite', $2, $3, $4::jsonb, FALSE)
         RETURNING id, type, title, body, payload, is_read, created_at`,
        [invitee.id, title, body, JSON.stringify(payload)],
      );
      const notifRow = notifIns.rows[0];
      const notification = {
        id: Number(notifRow.id),
        type: notifRow.type,
        title: notifRow.title,
        body: notifRow.body,
        payload: notifRow.payload,
        invitationStatus: 'pending',
        isRead: Boolean(notifRow.is_read),
        createdAt: notifRow.created_at,
      };

      if (hub) {
        hub.notifyUser(invitee.id, { type: 'notification', notification });
      }

      return res.status(201).json({
        ok: true,
        invitation: {
          id: Number(invitation.id),
          inviteeUserId: Number(invitee.id),
          inviteeUsername: invitee.username,
          status: invitation.status,
          createdAt: invitation.created_at,
        },
      });
    } catch (err) {
      return next(err);
    }
  });

  // 9. 대기 중인 초대 취소 (방장 전용)
  router.delete('/projects/:projectId/invitations/:invitationId', async (req, res, next) => {
    try {
      const row = await requireMembership(req.params.projectId, req.user.id);
      if (!row || row.my_role !== 'owner') {
        return res.status(403).json({ error: '방장만 초대를 취소할 수 있습니다.', code: 'FORBIDDEN' });
      }
      const invId = Number.parseInt(req.params.invitationId, 10);
      if (!Number.isFinite(invId)) return res.status(400).json({ error: '잘못된 초대 ID입니다.' });

      await pool.query(
        "UPDATE project_invitations SET status = 'revoked', responded_at = NOW() WHERE id = $1 AND project_id = $2 AND status = 'pending'",
        [invId, row.id],
      );
      return res.json({ ok: true });
    } catch (err) {
      return next(err);
    }
  });

  // 10. 멤버 내보내기(방장) 또는 프로젝트 나가기(팀원)
  router.delete('/projects/:projectId/members/:userId', async (req, res, next) => {
    try {
      const row = await requireMembership(req.params.projectId, req.user.id);
      if (!row) return res.status(404).json({ error: '프로젝트를 찾을 수 없습니다.', code: 'NOT_FOUND' });

      const targetId = Number.parseInt(req.params.userId, 10);
      if (!Number.isFinite(targetId)) return res.status(400).json({ error: '잘못된 사용자 ID입니다.' });
      if (targetId === Number(row.owner_user_id)) {
        return res.status(400).json({ error: '방장은 내보낼 수 없습니다.', code: 'CANNOT_REMOVE_OWNER' });
      }
      if (row.my_role !== 'owner' && targetId !== Number(req.user.id)) {
        return res.status(403).json({ error: '권한이 없습니다.', code: 'FORBIDDEN' });
      }

      await pool.query('DELETE FROM cloud_project_members WHERE project_id = $1 AND user_id = $2', [row.id, targetId]);
      if (hub) await hub.kickUserFromProject(row.id, targetId, targetId === Number(req.user.id) ? 'left' : 'removed');
      return res.json({ ok: true });
    } catch (err) {
      return next(err);
    }
  });

  // 11. 내 알림 목록 조회 (초대 수락/거절 상태 포함)
  router.get('/notifications', async (req, res, next) => {
    try {
      const nRes = await pool.query(
        `SELECT n.id, n.type, n.title, n.body, n.payload, n.is_read, n.created_at,
                pi.status AS invitation_status
           FROM notifications n
           LEFT JOIN project_invitations pi
             ON pi.id = NULLIF((n.payload->>'invitationId'), '')::bigint
          WHERE n.user_id = $1
          ORDER BY n.created_at DESC, n.id DESC
          LIMIT 50`,
        [req.user.id],
      );
      const notifications = nRes.rows.map((r) => ({
        id: Number(r.id),
        type: r.type,
        title: r.title,
        body: r.body,
        payload: r.payload || {},
        invitationStatus: r.invitation_status || '',
        isRead: Boolean(r.is_read),
        createdAt: r.created_at,
      }));
      const unreadCount = notifications.filter((n) => !n.isRead).length;
      return res.json({ ok: true, unreadCount, notifications });
    } catch (err) {
      return next(err);
    }
  });

  // 12. 알림 읽음 처리
  router.post('/notifications/read', jsonLarge, async (req, res, next) => {
    try {
      const data = parseBody(ReadNotifSchema, req.body || {}, res);
      if (!data) return;
      if (data.ids && data.ids.length > 0) {
        await pool.query(
          'UPDATE notifications SET is_read = TRUE WHERE user_id = $1 AND id = ANY($2::bigint[])',
          [req.user.id, data.ids],
        );
      } else {
        await pool.query('UPDATE notifications SET is_read = TRUE WHERE user_id = $1 AND is_read = FALSE', [req.user.id]);
      }
      return res.json({ ok: true });
    } catch (err) {
      return next(err);
    }
  });

  // 13. 협업 초대 수락 (무료 플랜 계정이라도 수락 즉시 협업 참여 가능)
  router.post('/invitations/:invitationId/accept', async (req, res, next) => {
    try {
      const invId = Number.parseInt(req.params.invitationId, 10);
      if (!Number.isFinite(invId)) return res.status(400).json({ error: '잘못된 초대 ID입니다.' });

      const invRes = await pool.query(
        `SELECT pi.id, pi.project_id, pi.inviter_user_id, pi.invitee_user_id, pi.status,
                cp.name AS project_name,
                owner_u.id AS owner_id, owner_u.role AS owner_role, owner_u.cloud_addon AS owner_cloud_addon
           FROM project_invitations pi
           JOIN cloud_projects cp ON cp.id = pi.project_id
           JOIN users owner_u ON owner_u.id = cp.owner_user_id
          WHERE pi.id = $1
          LIMIT 1`,
        [invId],
      );
      const inv = invRes.rows[0];
      if (!inv || Number(inv.invitee_user_id) !== Number(req.user.id)) {
        return res.status(404).json({ error: '초대를 찾을 수 없습니다.', code: 'NOT_FOUND' });
      }
      if (inv.status !== 'pending') {
        return res.status(409).json({ error: '이미 처리되었거나 취소된 초대입니다.', code: 'INVITATION_NOT_PENDING' });
      }

      const ownerEnt = getCloudEntitlement({ role: inv.owner_role, cloud_addon: inv.owner_cloud_addon });
      const memCntRes = await pool.query('SELECT COUNT(*)::int AS cnt FROM cloud_project_members WHERE project_id = $1', [
        inv.project_id,
      ]);
      if (ownerEnt.maxMembers > 0 && Number(memCntRes.rows[0]?.cnt || 0) >= ownerEnt.maxMembers) {
        return res.status(403).json({ error: '프로젝트의 최대 참여 인원이 이미 가득 찼습니다.', code: 'MEMBER_LIMIT_REACHED' });
      }

      const client = await pool.connect();
      try {
        await client.query('BEGIN');
        await client.query(
          `INSERT INTO cloud_project_members (project_id, user_id, role)
           VALUES ($1, $2, 'editor')
           ON CONFLICT (project_id, user_id) DO NOTHING`,
          [inv.project_id, req.user.id],
        );
        await client.query(
          "UPDATE project_invitations SET status = 'accepted', responded_at = NOW() WHERE id = $1",
          [invId],
        );
        await client.query(
          "UPDATE notifications SET is_read = TRUE WHERE user_id = $1 AND type = 'team_invite' AND (payload->>'invitationId') = $2",
          [req.user.id, String(invId)],
        );
        await client.query('COMMIT');
      } catch (err) {
        await client.query('ROLLBACK').catch(() => {});
        throw err;
      } finally {
        client.release();
      }

      const ackNotifRes = await pool.query(
        `INSERT INTO notifications (user_id, type, title, body, payload, is_read)
         VALUES ($1, 'invite_accepted', $2, $3, $4::jsonb, FALSE)
         RETURNING id, type, title, body, payload, is_read, created_at`,
        [
          inv.inviter_user_id,
          '초대 수락됨',
          `${displayName(req.user)}님이 '${inv.project_name}' 협업 초대를 수락했습니다.`,
          JSON.stringify({ projectId: inv.project_id, projectName: inv.project_name, username: req.user.username }),
        ],
      );
      if (hub && ackNotifRes.rows[0]) {
        const nr = ackNotifRes.rows[0];
        hub.notifyUser(inv.inviter_user_id, {
          type: 'notification',
          notification: {
            id: Number(nr.id),
            type: nr.type,
            title: nr.title,
            body: nr.body,
            payload: nr.payload,
            invitationStatus: '',
            isRead: false,
            createdAt: nr.created_at,
          },
        });
      }

      return res.json({
        ok: true,
        projectId: inv.project_id,
        projectName: inv.project_name,
      });
    } catch (err) {
      return next(err);
    }
  });

  // 14. 협업 초대 거절
  router.post('/invitations/:invitationId/decline', async (req, res, next) => {
    try {
      const invId = Number.parseInt(req.params.invitationId, 10);
      if (!Number.isFinite(invId)) return res.status(400).json({ error: '잘못된 초대 ID입니다.' });

      const invRes = await pool.query(
        `SELECT pi.id, pi.project_id, pi.inviter_user_id, pi.invitee_user_id, pi.status, cp.name AS project_name
           FROM project_invitations pi
           JOIN cloud_projects cp ON cp.id = pi.project_id
          WHERE pi.id = $1
          LIMIT 1`,
        [invId],
      );
      const inv = invRes.rows[0];
      if (!inv || Number(inv.invitee_user_id) !== Number(req.user.id)) {
        return res.status(404).json({ error: '초대를 찾을 수 없습니다.', code: 'NOT_FOUND' });
      }
      if (inv.status !== 'pending') {
        return res.status(409).json({ error: '이미 처리되었거나 취소된 초대입니다.', code: 'INVITATION_NOT_PENDING' });
      }

      await pool.query("UPDATE project_invitations SET status = 'declined', responded_at = NOW() WHERE id = $1", [invId]);
      await pool.query(
        "UPDATE notifications SET is_read = TRUE WHERE user_id = $1 AND type = 'team_invite' AND (payload->>'invitationId') = $2",
        [req.user.id, String(invId)],
      );

      const decNotifRes = await pool.query(
        `INSERT INTO notifications (user_id, type, title, body, payload, is_read)
         VALUES ($1, 'invite_declined', $2, $3, $4::jsonb, FALSE)
         RETURNING id, type, title, body, payload, is_read, created_at`,
        [
          inv.inviter_user_id,
          '초대 거절됨',
          `${displayName(req.user)}님이 '${inv.project_name}' 협업 초대를 거절했습니다.`,
          JSON.stringify({ projectId: inv.project_id, projectName: inv.project_name, username: req.user.username }),
        ],
      );
      if (hub && decNotifRes.rows[0]) {
        const nr = decNotifRes.rows[0];
        hub.notifyUser(inv.inviter_user_id, {
          type: 'notification',
          notification: {
            id: Number(nr.id),
            type: nr.type,
            title: nr.title,
            body: nr.body,
            payload: nr.payload,
            invitationStatus: '',
            isRead: false,
            createdAt: nr.created_at,
          },
        });
      }

      return res.json({ ok: true });
    } catch (err) {
      return next(err);
    }
  });

  return router;
}
