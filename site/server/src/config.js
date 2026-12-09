import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));

function decodeBase64Env(val) {
  if (!val) return '';
  return Buffer.from(val.trim(), 'base64').toString('utf8');
}

export function loadConfig(env = process.env) {
  const isProd = env.NODE_ENV === 'production';
  const port = Number.parseInt(env.PORT || '8080', 10);
  const host = env.HOST || '0.0.0.0';
  const appOrigin = (env.APP_ORIGIN || 'https://rennode.com').replace(/\/+$/, '');
  // Former site hostnames: web pages 301 to appOrigin, while /api and /ws keep answering for older app builds.
  const legacyHosts = new Set(
    (env.LEGACY_HOSTS ?? 'rennode.duckdns.org')
      .split(',')
      .map((s) => s.trim().toLowerCase())
      .filter(Boolean),
  );
  const databaseUrl = env.DATABASE_URL || '';
  const sessionSecret = env.SESSION_SECRET || '';
  const codeHmacSecret = env.CODE_HMAC_SECRET || sessionSecret;
  const adminApiKey = env.ADMIN_API_KEY || '';
  // Operator account: permanent Cloud Team add-on and reserved nickname, applied on every boot.
  const ownerUsername = (env.OWNER_USERNAME ?? 'dls1244').trim().toLowerCase();
  const ownerNickname = (env.OWNER_NICKNAME ?? 'Minong').trim();
  const adminEmails = new Set(
    (env.ADMIN_EMAILS || '')
      .split(',')
      .map((s) => s.trim().toLowerCase())
      .filter(Boolean),
  );

  const brevoApiKey = env.BREVO_API_KEY || '';
  const brevoSenderEmail = env.BREVO_SENDER_EMAIL || '';
  const brevoSenderName = env.BREVO_SENDER_NAME || 'RenNode Studio';

  const licensePrivateKeyPem =
    env.LICENSE_SIGNING_PRIVATE_KEY_PEM || decodeBase64Env(env.LICENSE_SIGNING_PRIVATE_KEY_B64);
  const licensePublicKeyPem =
    env.LICENSE_SIGNING_PUBLIC_KEY_PEM || decodeBase64Env(env.LICENSE_SIGNING_PUBLIC_KEY_B64);

  const staticDir = env.STATIC_DIR || path.resolve(here, '../../dist');
  const cloudStorageDir = env.CLOUD_STORAGE_DIR || path.resolve(here, '../.cloud-data');

  if (isProd) {
    const missing = [];
    if (!databaseUrl) missing.push('DATABASE_URL');
    if (sessionSecret.length < 32) missing.push('SESSION_SECRET (>=32 chars)');
    if (!licensePrivateKeyPem) missing.push('LICENSE_SIGNING_PRIVATE_KEY_B64');
    if (missing.length > 0) {
      throw new Error(`Missing required production environment variables: ${missing.join(', ')}`);
    }
  }

  return {
    isProd,
    port: Number.isFinite(port) && port > 0 ? port : 8080,
    host,
    appOrigin,
    legacyHosts,
    databaseUrl,
    sessionSecret: sessionSecret || 'dev-only-session-secret-not-for-production-use',
    codeHmacSecret: codeHmacSecret || 'dev-only-code-secret-not-for-production-use',
    adminApiKey,
    ownerUsername,
    ownerNickname,
    adminEmails,
    brevo: {
      apiKey: brevoApiKey,
      senderEmail: brevoSenderEmail,
      senderName: brevoSenderName,
    },
    licensePrivateKeyPem,
    licensePublicKeyPem,
    staticDir,
    cloudStorageDir,
    sessionTtlWebMs: 14 * 24 * 60 * 60 * 1000, // 14 days
    sessionTtlAppMs: 90 * 24 * 60 * 60 * 1000, // 90 days
    licenseCertTtlSec: 30 * 24 * 60 * 60, // 30 days offline grace, auto-refreshed on /api/auth/me
    verificationCodeTtlMs: 10 * 60 * 1000, // 10 minutes
    cookieName: 'rennode_sid',
  };
}
