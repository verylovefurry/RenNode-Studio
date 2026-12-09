import crypto from 'node:crypto';
import { promisify } from 'node:util';

const scryptAsync = promisify(crypto.scrypt);
const SCRYPT_KEYLEN = 64;
const SCRYPT_PARAMS = { N: 16384, r: 8, p: 1, maxmem: 64 * 1024 * 1024 };

// Crockford-like alphabet without ambiguous 0/O/1/I/L characters.
const KEY_ALPHABET = '23456789ABCDEFGHJKMNPQRSTUVWXYZ';

/** Constant-time buffer equality that safely checks length first (never throws RangeError). */
export function safeEqualBuffer(a, b) {
  if (!Buffer.isBuffer(a) || !Buffer.isBuffer(b)) return false;
  if (a.length !== b.length) return false;
  return crypto.timingSafeEqual(a, b);
}

/** Constant-time UTF-8 string equality via SHA-256 digest comparison. */
export function safeEqualString(a, b) {
  if (typeof a !== 'string' || typeof b !== 'string') return false;
  const ha = crypto.createHash('sha256').update(a, 'utf8').digest();
  const hb = crypto.createHash('sha256').update(b, 'utf8').digest();
  return safeEqualBuffer(ha, hb);
}

export async function hashPassword(password) {
  const salt = crypto.randomBytes(16);
  const derived = await scryptAsync(password, salt, SCRYPT_KEYLEN, SCRYPT_PARAMS);
  return `scrypt$${SCRYPT_PARAMS.N}$${SCRYPT_PARAMS.r}$${SCRYPT_PARAMS.p}$${salt.toString('hex')}$${Buffer.from(derived).toString('hex')}`;
}

export async function verifyPassword(password, storedHash) {
  if (typeof password !== 'string' || typeof storedHash !== 'string') return false;
  const parts = storedHash.split('$');
  if (parts.length !== 6 || parts[0] !== 'scrypt') return false;
  const N = Number.parseInt(parts[1], 10);
  const r = Number.parseInt(parts[2], 10);
  const p = Number.parseInt(parts[3], 10);
  const salt = Buffer.from(parts[4], 'hex');
  const expected = Buffer.from(parts[5], 'hex');
  if (!Number.isFinite(N) || !Number.isFinite(r) || !Number.isFinite(p) || salt.length === 0 || expected.length === 0) {
    return false;
  }
  const derived = Buffer.from(await scryptAsync(password, salt, expected.length, { N, r, p, maxmem: 64 * 1024 * 1024 }));
  return safeEqualBuffer(derived, expected);
}

export function sha256Hex(value) {
  return crypto.createHash('sha256').update(String(value), 'utf8').digest('hex');
}

export function hmacSha256Hex(secret, value) {
  return crypto.createHmac('sha256', secret).update(String(value), 'utf8').digest('hex');
}

export function generateSessionToken() {
  return crypto.randomBytes(32).toString('base64url');
}

export function generateVerificationCode() {
  return String(crypto.randomInt(0, 1_000_000)).padStart(6, '0');
}

export function generateTempPassword() {
  const upper = 'ABCDEFGHJKLMNPQRSTUVWXYZ';
  const lower = 'abcdefghijkmnopqrstuvwxyz';
  const digits = '23456789';
  const symbols = '!@#$%^&*';
  const all = upper + lower + digits + symbols;
  const chars = [
    upper[crypto.randomInt(0, upper.length)],
    upper[crypto.randomInt(0, upper.length)],
    lower[crypto.randomInt(0, lower.length)],
    lower[crypto.randomInt(0, lower.length)],
    digits[crypto.randomInt(0, digits.length)],
    digits[crypto.randomInt(0, digits.length)],
    symbols[crypto.randomInt(0, symbols.length)],
  ];
  while (chars.length < 14) {
    chars.push(all[crypto.randomInt(0, all.length)]);
  }
  // Fisher-Yates shuffle with CSPRNG
  for (let i = chars.length - 1; i > 0; i -= 1) {
    const j = crypto.randomInt(0, i + 1);
    [chars[i], chars[j]] = [chars[j], chars[i]];
  }
  return chars.join('');
}

export function generateLicenseKey(planCode) {
  const prefix = planCode === 'creator' ? 'CRT' : 'PRO';
  const seg = () => {
    let out = '';
    for (let i = 0; i < 4; i += 1) {
      out += KEY_ALPHABET[crypto.randomInt(0, KEY_ALPHABET.length)];
    }
    return out;
  };
  return `RNND-${prefix}-${seg()}-${seg()}-${seg()}`;
}

export function maskEmail(email) {
  if (typeof email !== 'string' || !email.includes('@')) return '';
  const [local, domain] = email.split('@');
  if (local.length <= 2) return `${local[0] || '*'}*@${domain}`;
  return `${local.slice(0, 2)}${'*'.repeat(Math.min(6, Math.max(2, local.length - 2)))}@${domain}`;
}

/**
 * Signs a license entitlement payload using ECDSA P-256 + SHA-256 in IEEE-P1363 format (raw 64-byte r||s).
 * This exact 64-byte signature is verified natively on Windows using CNG BCryptVerifySignature without ASN.1 parsing.
 */
export function signLicenseCert(payload, privateKeyPem) {
  if (!privateKeyPem) return null;
  const encodedPayload = Buffer.from(JSON.stringify(payload), 'utf8').toString('base64url');
  const sig = crypto.sign('sha256', Buffer.from(encodedPayload, 'utf8'), {
    key: privateKeyPem,
    dsaEncoding: 'ieee-p1363',
  });
  return `${encodedPayload}.${sig.toString('base64url')}`;
}

export function verifyLicenseCert(cert, publicKeyPem) {
  if (!cert || !publicKeyPem || typeof cert !== 'string') return null;
  const parts = cert.split('.');
  if (parts.length !== 2) return null;
  const [encodedPayload, encodedSig] = parts;
  const sig = Buffer.from(encodedSig, 'base64url');
  if (sig.length !== 64) return null;
  const ok = crypto.verify(
    'sha256',
    Buffer.from(encodedPayload, 'utf8'),
    { key: publicKeyPem, dsaEncoding: 'ieee-p1363' },
    sig,
  );
  if (!ok) return null;
  try {
    return JSON.parse(Buffer.from(encodedPayload, 'base64url').toString('utf8'));
  } catch {
    return null;
  }
}
