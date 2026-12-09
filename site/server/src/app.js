import fs from 'node:fs';
import path from 'node:path';
import compression from 'compression';
import cookieParser from 'cookie-parser';
import express from 'express';
import rateLimit from 'express-rate-limit';
import { createCsrfGuard, createSecurityHeaders, safeResolveUnder } from './middleware.js';
import { createAdminRouter } from './routes/admin.js';
import { createAuthRouter } from './routes/auth.js';
import { COLLAB_IP_LIMIT_PER_MIN, RATE_LIMITED_BODY, createCollabRouter } from './routes/collab.js';
import { createReleaseRouter } from './routes/release.js';
import { createLocalDiskStorage } from './storageService.js';

export function createApp({ pool, cfg, mailer, storage = null, collabHub = null, disableRateLimit = false }) {
  const app = express();
  app.disable('x-powered-by');
  app.set('trust proxy', 1);

  const cloudStorage = storage || createLocalDiskStorage(cfg.cloudStorageDir);

  app.use(createSecurityHeaders());
  app.use(compression());
  app.use(cookieParser());
  // Parse 64kb JSON for auth/admin routes while leaving /api/collab routes to manage their own larger JSON/binary limits.
  const smallJson = express.json({ limit: '64kb' });
  app.use((req, res, next) => {
    if (req.path.startsWith('/api/collab')) return next();
    return smallJson(req, res, next);
  });

  // Handle malformed JSON bodies cleanly as 400
  app.use((err, _req, res, next) => {
    if (err && err.type === 'entity.parse.failed') {
      return res.status(400).json({ error: 'JSON 요청 형식이 올바르지 않습니다.', code: 'BAD_JSON' });
    }
    return next(err);
  });

  // Healthcheck (compatible with existing NPM / Docker healthcheck)
  app.get('/healthz', (_req, res) => {
    res.setHeader('Cache-Control', 'no-store');
    res.type('text/plain').send('ok\n');
  });

  // Global API rate limit & CSRF protection.
  // /api/collab is excluded: the desktop app's signed-in traffic (status/notification lists, asset
  // transfers) is limited per user inside the collab router, with only a generous per-IP backstop here,
  // so teammates behind one address (or one proxy) no longer exhaust a shared 120/min budget.
  const apiLimiter = disableRateLimit
    ? (_req, _res, next) => next()
    : rateLimit({
        windowMs: 60 * 1000,
        max: 120,
        standardHeaders: true,
        legacyHeaders: false,
        skip: (req) => req.path === '/collab' || req.path.startsWith('/collab/'),
        message: RATE_LIMITED_BODY,
      });
  const collabIpLimiter = disableRateLimit
    ? (_req, _res, next) => next()
    : rateLimit({
        windowMs: 60 * 1000,
        max: COLLAB_IP_LIMIT_PER_MIN,
        standardHeaders: true,
        legacyHeaders: false,
        message: RATE_LIMITED_BODY,
      });

  app.use('/api', apiLimiter);
  app.use('/api/collab', collabIpLimiter);
  app.use('/api', createCsrfGuard(cfg));

  app.use('/api/release', createReleaseRouter());
  app.use('/api/auth', createAuthRouter({ pool, cfg, mailer, disableRateLimit, collabHub }));
  app.use('/api/admin', createAdminRouter({ pool, cfg, mailer }));
  app.use('/api/collab', createCollabRouter({ pool, cfg, storage: cloudStorage, hub: collabHub, disableRateLimit }));

  app.use('/api', (_req, res) => {
    res.setHeader('Cache-Control', 'no-store, private');
    res.status(404).json({ error: '요청한 API를 찾을 수 없습니다.', code: 'NOT_FOUND' });
  });

  // Web pages requested on a former hostname move permanently to the primary domain.
  const legacyHosts = cfg.legacyHosts ?? new Set();
  app.use((req, res, next) => {
    if ((req.method !== 'GET' && req.method !== 'HEAD') || !legacyHosts.has(req.hostname)) return next();
    return res.redirect(301, `${cfg.appOrigin}${req.originalUrl}`);
  });

  // Static site hosting with safeResolveUnder + malformed percent-encoding 400 handling
  const staticRoot = path.resolve(cfg.staticDir);
  app.get('*', (req, res, next) => {
    const rawPath = req.path === '/' ? '/index.html' : req.path;
    const { badEncoding, filePath } = safeResolveUnder(staticRoot, rawPath);
    if (badEncoding) {
      return res.status(400).type('text/plain').send('Bad Request\n');
    }
    if (!filePath) {
      return res.status(403).type('text/plain').send('Forbidden\n');
    }

    let target = filePath;
    try {
      const stat = fs.statSync(target);
      if (stat.isDirectory()) {
        target = path.join(target, 'index.html');
        fs.accessSync(target, fs.constants.R_OK);
      }
    } catch {
      return res.status(404).type('text/plain').send('Not Found\n');
    }

    if (rawPath.startsWith('/assets/')) {
      res.setHeader('Cache-Control', 'public, max-age=31536000, immutable');
    } else if (rawPath.startsWith('/manual/img/')) {
      res.setHeader('Cache-Control', 'public, max-age=604800');
    } else {
      res.setHeader('Cache-Control', 'no-cache');
    }

    return res.sendFile(target, (err) => {
      if (err && !res.headersSent) next(err);
    });
  });

  // Generic error handler without leaking stack traces or internal details
  app.use((err, _req, res, _next) => {
    if (err instanceof URIError) {
      return res.status(400).json({ error: '잘못된 URL 인코딩입니다.', code: 'BAD_URL' });
    }
    console.error('[server] unhandled error:', err?.message || err);
    if (res.headersSent) return;
    res.setHeader('Cache-Control', 'no-store, private');
    res.status(500).json({ error: '서버 내부 오류가 발생했습니다.', code: 'INTERNAL_ERROR' });
  });

  return app;
}
