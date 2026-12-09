import fs from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import pg from 'pg';

const here = path.dirname(fileURLToPath(import.meta.url));
const schemaPath = path.resolve(here, '../db/schema.sql');

export function createPool(databaseUrl) {
  return new pg.Pool({
    connectionString: databaseUrl,
    max: 10,
    idleTimeoutMillis: 30_000,
    connectionTimeoutMillis: 10_000,
  });
}

export async function ensureSchema(pool) {
  const sql = await fs.readFile(schemaPath, 'utf8');
  await pool.query(sql);
}

export async function cleanupExpired(pool) {
  await pool.query('DELETE FROM sessions WHERE expires_at <= NOW()');
  await pool.query("DELETE FROM email_verifications WHERE expires_at <= NOW() - INTERVAL '1 day'");
}

export async function writeAudit(pool, { userId = null, event, ip = null, detail = {} }) {
  try {
    await pool.query(
      'INSERT INTO auth_audit_logs (user_id, event, ip_address, detail) VALUES ($1, $2, $3, $4::jsonb)',
      [userId, event, ip ? String(ip).slice(0, 64) : null, JSON.stringify(detail)],
    );
  } catch (err) {
    console.error('[audit] insert failed:', err?.message || err);
  }
}

/**
 * The operator's own account keeps the Cloud Team add-on permanently and gets its reserved nickname.
 * Runs on every boot, so a manual downgrade is restored on the next start.
 */
export async function applyOwnerAccount(pool, { username, nickname }) {
  if (!username) return;
  const res = await pool.query(
    `UPDATE users SET cloud_addon = 'cloud_team', updated_at = NOW()
      WHERE LOWER(username) = LOWER($1) AND cloud_addon <> 'cloud_team'
      RETURNING id`,
    [username],
  );
  if (res.rowCount) console.log(`[owner] cloud_team applied to user ${res.rows[0].id}`);
  if (!nickname) return;
  const nick = await pool.query(
    `UPDATE users SET nickname = $2, updated_at = NOW()
      WHERE LOWER(username) = LOWER($1) AND nickname IS NULL
        AND NOT EXISTS (SELECT 1 FROM users o WHERE LOWER(o.nickname) = LOWER($2))
      RETURNING id`,
    [username, nickname],
  );
  if (nick.rowCount) console.log(`[owner] nickname set for user ${nick.rows[0].id}`);
}
