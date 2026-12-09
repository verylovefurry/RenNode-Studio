import { generateLicenseKey, maskEmail, signLicenseCert } from './crypto.js';
import { writeAudit } from './db.js';

export const PLAN_CODES = ['free', 'pro', 'creator'];

export function resolveEffectiveRole(user, cfg) {
  if (cfg.adminEmails && cfg.adminEmails.size > 0) {
    return cfg.adminEmails.has(String(user.email || '').toLowerCase()) ? 'admin' : 'user';
  }
  return user.role === 'admin' ? 'admin' : 'user';
}

export async function getUserActiveLicense(pool, userId) {
  const res = await pool.query(
    `SELECT id, license_key, plan_code, status, source, order_ref, issued_at
       FROM licenses
      WHERE user_id = $1 AND status = 'active'
      ORDER BY issued_at DESC, id DESC
      LIMIT 1`,
    [userId],
  );
  return res.rows[0] || null;
}

export function buildLicenseCert(user, activeLicense, cfg) {
  if (!cfg.licensePrivateKeyPem) return null;
  const nowSec = Math.floor(Date.now() / 1000);
  const effectivePlan =
    activeLicense && activeLicense.status === 'active' && (user.plan_code === 'pro' || user.plan_code === 'creator')
      ? user.plan_code
      : 'free';

  const payload = {
    v: 1,
    uid: Number(user.id),
    u: user.username,
    plan: effectivePlan,
    key: effectivePlan === 'free' ? '' : activeLicense.license_key,
    iat: nowSec,
    exp: nowSec + cfg.licenseCertTtlSec,
  };
  return signLicenseCert(payload, cfg.licensePrivateKeyPem);
}

export function buildUserProfile(user, activeLicense, cfg) {
  const role = resolveEffectiveRole(user, cfg);
  const license =
    activeLicense && activeLicense.status === 'active'
      ? {
          licenseKey: activeLicense.license_key,
          planCode: activeLicense.plan_code,
          status: activeLicense.status,
          issuedAt: activeLicense.issued_at,
        }
      : null;

  return {
    id: Number(user.id),
    username: user.username,
    nickname: user.nickname || null,
    maskedEmail: maskEmail(user.email),
    role,
    planCode: user.plan_code,
    cloudAddon: user.cloud_addon || 'none',
    planPurchasedAt: user.plan_purchased_at || null,
    mustChangePassword: Boolean(user.must_change_password),
    license,
    licenseCert: buildLicenseCert(user, activeLicense, cfg),
    createdAt: user.created_at,
  };
}

/**
 * Grants or updates a user's plan and issues a unique license key inside a transaction.
 * Designed so future payment checkout / webhook handlers can call this directly.
 */
export async function grantPlanToUser(
  pool,
  { userId, planCode, source = 'admin', orderRef = null, grantedBy = 'admin', note = null, ip = null },
) {
  if (!PLAN_CODES.includes(planCode)) {
    const err = new Error('INVALID_PLAN_CODE');
    err.status = 400;
    throw err;
  }

  const client = await pool.connect();
  try {
    await client.query('BEGIN');

    const userRes = await client.query(
      'SELECT id, username, email, role, plan_code, cloud_addon, plan_purchased_at, must_change_password, created_at, nickname FROM users WHERE id = $1 FOR UPDATE',
      [userId],
    );
    const user = userRes.rows[0];
    if (!user) {
      const err = new Error('USER_NOT_FOUND');
      err.status = 404;
      throw err;
    }

    let issuedLicense = null;

    if (planCode === 'free') {
      await client.query(
        `UPDATE licenses SET status = 'revoked', revoked_at = NOW() WHERE user_id = $1 AND status = 'active'`,
        [userId],
      );
      await client.query(
        `UPDATE users SET plan_code = 'free', plan_purchased_at = NULL, updated_at = NOW() WHERE id = $1`,
        [userId],
      );
    } else {
      // Idempotency check if orderRef is provided (e.g. future payment webhook retry)
      if (orderRef) {
        const existingOrder = await client.query(
          'SELECT id, user_id, license_key, plan_code, status, source, order_ref, issued_at FROM licenses WHERE order_ref = $1 LIMIT 1',
          [orderRef],
        );
        if (existingOrder.rows[0]) {
          await client.query('COMMIT');
          const refreshed = await pool.query(
            'SELECT id, username, email, role, plan_code, cloud_addon, plan_purchased_at, must_change_password, created_at, nickname FROM users WHERE id = $1',
            [userId],
          );
          return { user: refreshed.rows[0], license: existingOrder.rows[0], duplicateOrder: true };
        }
      }

      // Revoke any previous active license before issuing the new unique license for the granted plan.
      await client.query(
        `UPDATE licenses SET status = 'revoked', revoked_at = NOW() WHERE user_id = $1 AND status = 'active'`,
        [userId],
      );

      // Generate a unique license key (retry on astronomical collision).
      for (let attempt = 0; attempt < 5; attempt += 1) {
        const candidateKey = generateLicenseKey(planCode);
        try {
          const ins = await client.query(
            `INSERT INTO licenses (user_id, license_key, plan_code, status, source, order_ref, granted_by, note)
             VALUES ($1, $2, $3, 'active', $4, $5, $6, $7)
             RETURNING id, license_key, plan_code, status, source, order_ref, issued_at`,
            [userId, candidateKey, planCode, source, orderRef, grantedBy, note],
          );
          issuedLicense = ins.rows[0];
          break;
        } catch (err) {
          if (err && err.code === '23505' && attempt < 4) continue;
          throw err;
        }
      }

      await client.query(
        `UPDATE users SET plan_code = $2, plan_purchased_at = NOW(), updated_at = NOW() WHERE id = $1`,
        [userId, planCode],
      );
    }

    const updatedRes = await client.query(
      'SELECT id, username, email, role, plan_code, cloud_addon, plan_purchased_at, must_change_password, created_at, nickname FROM users WHERE id = $1',
      [userId],
    );
    await client.query('COMMIT');

    await writeAudit(pool, {
      userId,
      event: planCode === 'free' ? 'license_revoke' : 'plan_grant',
      ip,
      detail: { planCode, source, hasLicense: Boolean(issuedLicense), grantedBy },
    });

    return { user: updatedRes.rows[0], license: issuedLicense, duplicateOrder: false };
  } catch (err) {
    await client.query('ROLLBACK').catch(() => {});
    throw err;
  } finally {
    client.release();
  }
}
