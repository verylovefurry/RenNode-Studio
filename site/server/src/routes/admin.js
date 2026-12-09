import express from 'express';
import { z } from 'zod';
import { CLOUD_ADDONS } from '../cloudPlan.js';
import { writeAudit } from '../db.js';
import { buildUserProfile, getUserActiveLicense, grantPlanToUser } from '../licenseService.js';
import { createRequireAdmin, getClientIp, noStore } from '../middleware.js';

const GrantSchema = z
  .object({
    userId: z.number().int().positive().optional(),
    username: z.string().trim().toLowerCase().min(1).max(32).optional(),
    email: z.string().trim().toLowerCase().email().max(254).optional(),
    planCode: z.enum(['free', 'pro', 'creator']),
    source: z.enum(['admin', 'manual', 'checkout', 'webhook']).default('admin'),
    orderRef: z.string().trim().max(120).optional(),
    note: z.string().trim().max(200).optional(),
    sendEmail: z.boolean().default(true),
  })
  .refine((v) => Boolean(v.userId || v.username || v.email), {
    message: 'userId, username, email 중 하나를 지정해야 합니다.',
  });

const GrantCloudSchema = z
  .object({
    userId: z.number().int().positive().optional(),
    username: z.string().trim().toLowerCase().min(1).max(32).optional(),
    email: z.string().trim().toLowerCase().email().max(254).optional(),
    cloudAddon: z.enum(CLOUD_ADDONS),
    note: z.string().trim().max(200).optional(),
  })
  .refine((v) => Boolean(v.userId || v.username || v.email), {
    message: 'userId, username, email 중 하나를 지정해야 합니다.',
  });

export function createAdminRouter({ pool, cfg, mailer }) {
  const router = express.Router();
  router.use(noStore);
  router.use(createRequireAdmin(pool, cfg));

  // 유저 및 라이선스 목록 조회 (이메일은 마스킹하여 반환)
  router.get('/users', async (req, res, next) => {
    try {
      const q = String(req.query.q || '').trim().toLowerCase();
      const limit = Math.min(100, Math.max(1, Number.parseInt(String(req.query.limit || '50'), 10) || 50));

      let rows;
      if (q) {
        const result = await pool.query(
          `SELECT u.id, u.username, u.email, u.role, u.plan_code, u.cloud_addon,
                  u.plan_purchased_at, u.must_change_password, u.created_at, u.nickname,
                  l.license_key, l.plan_code AS license_plan_code, l.status AS license_status, l.issued_at AS license_issued_at
             FROM users u
             LEFT JOIN LATERAL (
               SELECT license_key, plan_code, status, issued_at
                 FROM licenses
                WHERE user_id = u.id AND status = 'active'
                ORDER BY issued_at DESC, id DESC
                LIMIT 1
             ) l ON TRUE
            WHERE LOWER(u.username) LIKE $1 OR LOWER(u.email) LIKE $1
            ORDER BY u.id DESC
            LIMIT $2`,
          [`%${q}%`, limit],
        );
        rows = result.rows;
      } else {
        const result = await pool.query(
          `SELECT u.id, u.username, u.email, u.role, u.plan_code, u.cloud_addon,
                  u.plan_purchased_at, u.must_change_password, u.created_at, u.nickname,
                  l.license_key, l.plan_code AS license_plan_code, l.status AS license_status, l.issued_at AS license_issued_at
             FROM users u
             LEFT JOIN LATERAL (
               SELECT license_key, plan_code, status, issued_at
                 FROM licenses
                WHERE user_id = u.id AND status = 'active'
                ORDER BY issued_at DESC, id DESC
                LIMIT 1
             ) l ON TRUE
            ORDER BY u.id DESC
            LIMIT $1`,
          [limit],
        );
        rows = result.rows;
      }

      const users = rows.map((r) =>
        buildUserProfile(
          r,
          r.license_key
            ? {
                license_key: r.license_key,
                plan_code: r.license_plan_code,
                status: r.license_status,
                issued_at: r.license_issued_at,
              }
            : null,
          cfg,
        ),
      );
      return res.json({ ok: true, users });
    } catch (err) {
      return next(err);
    }
  });

  // 플랜 및 고유 라이선스 부여 (결제 구현 전 관리자/테스트 부여 및 향후 결제 웹훅 연동 기반)
  router.post('/licenses/grant', async (req, res, next) => {
    try {
      const parsed = GrantSchema.safeParse(req.body);
      if (!parsed.success) {
        return res.status(400).json({ error: parsed.error.issues[0]?.message || '요청 형식이 올바르지 않습니다.', code: 'VALIDATION_ERROR' });
      }
      const data = parsed.data;

      let targetUserId = data.userId;
      if (!targetUserId) {
        const findRes = data.username
          ? await pool.query('SELECT id FROM users WHERE LOWER(username) = LOWER($1) LIMIT 1', [data.username])
          : await pool.query('SELECT id FROM users WHERE LOWER(email) = LOWER($1) LIMIT 1', [data.email]);
        targetUserId = findRes.rows[0]?.id;
      }
      if (!targetUserId) {
        return res.status(404).json({ error: '대상 사용자를 찾을 수 없습니다.', code: 'USER_NOT_FOUND' });
      }

      const granted = await grantPlanToUser(pool, {
        userId: Number(targetUserId),
        planCode: data.planCode,
        source: data.source,
        orderRef: data.orderRef || null,
        grantedBy: req.adminActor || 'admin',
        note: data.note || null,
        ip: getClientIp(req),
      });

      let emailSent = false;
      if (data.sendEmail && !granted.duplicateOrder && granted.license && mailer.isConfigured) {
        try {
          await mailer.sendPlanGranted({
            toEmail: granted.user.email,
            username: granted.user.username,
            planCode: granted.license.plan_code,
            licenseKey: granted.license.license_key,
          });
          emailSent = true;
        } catch (mailErr) {
          console.error('[admin] plan granted email failed:', mailErr?.message || mailErr);
        }
      }

      return res.json({
        ok: true,
        duplicateOrder: granted.duplicateOrder,
        emailSent,
        user: buildUserProfile(granted.user, granted.license, cfg),
      });
    } catch (err) {
      if (err?.status) {
        return res.status(err.status).json({ error: err.message });
      }
      return next(err);
    }
  });

  // 클라우드 협업 애드온 부여 (admin 전용 / 향후 결제 웹훅 연동 기반)
  router.post('/cloud/grant', async (req, res, next) => {
    try {
      const parsed = GrantCloudSchema.safeParse(req.body);
      if (!parsed.success) {
        return res.status(400).json({ error: parsed.error.issues[0]?.message || '요청 형식이 올바르지 않습니다.', code: 'VALIDATION_ERROR' });
      }
      const data = parsed.data;

      let targetUserId = data.userId;
      if (!targetUserId) {
        const findRes = data.username
          ? await pool.query('SELECT id FROM users WHERE LOWER(username) = LOWER($1) LIMIT 1', [data.username])
          : await pool.query('SELECT id FROM users WHERE LOWER(email) = LOWER($1) LIMIT 1', [data.email]);
        targetUserId = findRes.rows[0]?.id;
      }
      if (!targetUserId) {
        return res.status(404).json({ error: '대상 사용자를 찾을 수 없습니다.', code: 'USER_NOT_FOUND' });
      }

      const upd = await pool.query(
        `UPDATE users SET cloud_addon = CASE WHEN LOWER(username) = $3 THEN 'cloud_team' ELSE $2 END, updated_at = NOW()
          WHERE id = $1
          RETURNING id, username, email, role, plan_code, cloud_addon, plan_purchased_at, must_change_password, created_at, nickname`,
        [Number(targetUserId), data.cloudAddon, cfg.ownerUsername || ''],
      );
      const user = upd.rows[0];
      if (!user) {
        return res.status(404).json({ error: '대상 사용자를 찾을 수 없습니다.', code: 'USER_NOT_FOUND' });
      }

      await writeAudit(pool, {
        userId: Number(user.id),
        event: 'cloud_addon_grant',
        ip: getClientIp(req),
        detail: { cloudAddon: data.cloudAddon, grantedBy: req.adminActor || 'admin', note: data.note || null },
      });

      const activeLicense = await getUserActiveLicense(pool, user.id);
      return res.json({
        ok: true,
        user: buildUserProfile(user, activeLicense, cfg),
      });
    } catch (err) {
      return next(err);
    }
  });

  return router;
}
