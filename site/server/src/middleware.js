import path from 'node:path';
import helmet from 'helmet';
import { safeEqualString, sha256Hex } from './crypto.js';
import { resolveEffectiveRole } from './licenseService.js';

const MUTATING_METHODS = new Set(['POST', 'PUT', 'PATCH', 'DELETE']);

export function createSecurityHeaders() {
  const helmetMw = helmet({
    contentSecurityPolicy: {
      directives: {
        defaultSrc: ["'self'"],
        scriptSrc: [
          "'self'",
          "'sha256-RunMe3+cPfVv576f5cfDw1/XwNeVphsoQu5niL/nvCs='",
          "'sha256-sa2BD07tH4oO53uT1B5vNSLM2+gcrREM4WTXttKp6oU='",
        ],
        scriptSrcAttr: ["'none'"],
        styleSrc: ["'self'", 'https://api.fontshare.com', 'https://fonts.googleapis.com'],
        styleSrcAttr: ["'unsafe-inline'"],
        fontSrc: ["'self'", 'https://cdn.fontshare.com', 'https://fonts.gstatic.com'],
        imgSrc: ["'self'", 'data:'],
        connectSrc: ["'self'"],
        objectSrc: ["'none'"],
        baseUri: ["'self'"],
        formAction: ["'self'"],
        frameAncestors: ["'none'"],
        upgradeInsecureRequests: [],
      },
    },
    hsts: { maxAge: 31536000, includeSubDomains: true },
    frameguard: { action: 'deny' },
    referrerPolicy: { policy: 'strict-origin-when-cross-origin' },
    crossOriginOpenerPolicy: { policy: 'same-origin' },
  });

  return (req, res, next) => {
    res.setHeader('Permissions-Policy', 'camera=(), microphone=(), geolocation=(), payment=()');
    return helmetMw(req, res, next);
  };
}

export function noStore(_req, res, next) {
  res.setHeader('Cache-Control', 'no-store, private');
  next();
}

export function getClientIp(req) {
  const ip = req.ip || req.socket?.remoteAddress || '';
  return String(ip).slice(0, 64);
}

/**
 * CSRF protection for mutating API requests.
 * - Browser requests (including cookie-authenticated requests) MUST satisfy Sec-Fetch-Site and Origin matching.
 * - Native desktop app (WinHTTP) requests do not send browser cookies or Origin; they identify with
 *   `X-RenNode-Client: desktop` or `Authorization: Bearer ...` and never rely on ambient cookies.
 */
export function createCsrfGuard(cfg) {
  const allowedOrigins = new Set([cfg.appOrigin]);
  if (!cfg.isProd) {
    allowedOrigins.add(`http://localhost:${cfg.port}`);
    allowedOrigins.add(`http://127.0.0.1:${cfg.port}`);
    allowedOrigins.add('http://localhost:5173');
    allowedOrigins.add('http://127.0.0.1:5173');
  }

  return (req, res, next) => {
    if (!MUTATING_METHODS.has(req.method)) return next();

    const origin = req.get('origin');
    const fetchSite = (req.get('sec-fetch-site') || '').toLowerCase();
    const isDesktopHeader = req.get('x-rennode-client') === 'desktop';
    const hasBearer = (req.get('authorization') || '').startsWith('Bearer ');
    const hasAdminKey = Boolean(req.get('x-admin-api-key'));
    const hasSessionCookie = Boolean(req.cookies?.[cfg.cookieName]);

    // Any request carrying Sec-Fetch-Site (always sent by modern browsers) must be same-origin or none.
    if (fetchSite && fetchSite !== 'same-origin' && fetchSite !== 'none') {
      return res.status(403).json({ error: '잘못된 출처의 요청입니다.', code: 'CSRF_FORBIDDEN' });
    }

    // Any request carrying Origin must match allowed origins or the request's own Host.
    if (origin) {
      const host = req.get('host');
      const proto = req.secure || req.get('x-forwarded-proto') === 'https' ? 'https' : 'http';
      const selfOrigin = host ? `${proto}://${host}` : '';
      if (!allowedOrigins.has(origin) && origin !== selfOrigin) {
        return res.status(403).json({ error: '허용되지 않은 출처의 요청입니다.', code: 'CSRF_FORBIDDEN' });
      }
      return next();
    }

    // No Origin header: allow non-cookie programmatic clients (desktop app, Bearer token, admin API key),
    // or same-origin non-browser tests when no cross-site header is present.
    if (hasSessionCookie && !isDesktopHeader && !hasBearer && !hasAdminKey) {
      // Browser fetch/XHR with cookies on mutating requests sends Origin or Sec-Fetch-Site: same-origin.
      if (fetchSite === 'same-origin' || fetchSite === 'none') return next();
      const referer = req.get('referer');
      if (referer) {
        try {
          const refOrigin = new URL(referer).origin;
          if (allowedOrigins.has(refOrigin)) return next();
        } catch {
          return res.status(403).json({ error: '출처를 확인할 수 없습니다.', code: 'CSRF_FORBIDDEN' });
        }
        return res.status(403).json({ error: '허용되지 않은 Referer입니다.', code: 'CSRF_FORBIDDEN' });
      }
      if (!cfg.isProd) return next();
      return res.status(403).json({ error: '출처 확인 헤더가 필요합니다.', code: 'CSRF_FORBIDDEN' });
    }

    return next();
  };
}

export function extractAuthToken(req, cfg) {
  const authHeader = req.get('authorization') || '';
  if (authHeader.startsWith('Bearer ')) {
    const token = authHeader.slice(7).trim();
    if (token) return { token, transport: 'bearer' };
  }
  // Desktop clients must use Bearer tokens, never ambient cookies.
  if (req.get('x-rennode-client') === 'desktop') return null;
  const cookieToken = req.cookies?.[cfg.cookieName];
  if (cookieToken && typeof cookieToken === 'string') {
    return { token: cookieToken, transport: 'cookie' };
  }
  return null;
}

export function createRequireAuth(pool, cfg) {
  return async (req, res, next) => {
    try {
      const extracted = extractAuthToken(req, cfg);
      if (!extracted) {
        return res.status(401).json({ error: '로그인이 필요합니다.', code: 'UNAUTHORIZED' });
      }
      const tokenHash = sha256Hex(extracted.token);
      const result = await pool.query(
        `SELECT s.id AS session_id, s.client_type, s.expires_at,
                u.id, u.username, u.email, u.role, u.plan_code, u.cloud_addon,
                u.plan_purchased_at, u.must_change_password, u.created_at, u.nickname
           FROM sessions s
           JOIN users u ON u.id = s.user_id
          WHERE s.token_hash = $1 AND s.expires_at > NOW()
          LIMIT 1`,
        [tokenHash],
      );
      const row = result.rows[0];
      if (!row) {
        return res.status(401).json({ error: '세션이 만료되었거나 유효하지 않습니다.', code: 'UNAUTHORIZED' });
      }

      req.authSession = { id: row.session_id, tokenHash, clientType: row.client_type, transport: extracted.transport };
      req.user = {
        id: row.id,
        username: row.username,
        email: row.email,
        role: resolveEffectiveRole(row, cfg),
        plan_code: row.plan_code,
        cloud_addon: row.cloud_addon,
        plan_purchased_at: row.plan_purchased_at,
        must_change_password: row.must_change_password,
        created_at: row.created_at,
        nickname: row.nickname || null,
      };

      // Non-blocking last_seen update
      pool.query('UPDATE sessions SET last_seen_at = NOW() WHERE id = $1', [row.session_id]).catch(() => {});
      return next();
    } catch (err) {
      return next(err);
    }
  };
}

export function createRequireAdmin(pool, cfg) {
  const requireAuth = createRequireAuth(pool, cfg);
  return async (req, res, next) => {
    const providedKey = req.get('x-admin-api-key');
    if (providedKey && cfg.adminApiKey && safeEqualString(providedKey, cfg.adminApiKey)) {
      req.adminActor = 'api-key';
      return next();
    }
    return requireAuth(req, res, (err) => {
      if (err) return next(err);
      if (!req.user || req.user.role !== 'admin') {
        return res.status(403).json({ error: '관리자 권한이 필요합니다.', code: 'FORBIDDEN' });
      }
      req.adminActor = req.user.username;
      return next();
    });
  };
}

export function setSessionCookie(res, token, cfg) {
  res.cookie(cfg.cookieName, token, {
    httpOnly: true,
    sameSite: 'lax',
    secure: cfg.isProd,
    path: '/',
    maxAge: cfg.sessionTtlWebMs,
  });
}

export function clearSessionCookie(res, cfg) {
  res.clearCookie(cfg.cookieName, {
    httpOnly: true,
    sameSite: 'lax',
    secure: cfg.isProd,
    path: '/',
  });
}

/** Resolves a URL path safely under rootDir, returning null if traversal or invalid encoding occurs. */
export function safeResolveUnder(rootDir, rawUrlPath) {
  let decoded;
  try {
    decoded = decodeURIComponent(rawUrlPath);
  } catch {
    return { badEncoding: true, filePath: null };
  }
  if (decoded.includes('\0')) return { badEncoding: true, filePath: null };
  const stripped = decoded.replace(/^\/+/, '');
  const rootAbs = path.resolve(rootDir);
  const resolved = path.resolve(rootAbs, stripped);
  if (resolved !== rootAbs && !resolved.startsWith(rootAbs + path.sep)) {
    return { badEncoding: false, filePath: null };
  }
  return { badEncoding: false, filePath: resolved };
}
