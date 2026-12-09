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
