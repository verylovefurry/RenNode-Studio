import express from 'express';

const GITHUB_LATEST_URL = 'https://api.github.com/repos/verylovefurry/RenNode-Studio/releases/latest';
const CACHE_TTL_MS = 10 * 60 * 1000;

export function createReleaseRouter() {
  const router = express.Router();
  let cachedBody = null;
  let cachedAt = 0;

  router.get('/latest', async (_req, res) => {
    const now = Date.now();
    if (cachedBody && now - cachedAt < CACHE_TTL_MS) {
      res.setHeader('Cache-Control', 'public, max-age=300');
      res.setHeader('X-Cache-Status', 'HIT');
      return res.type('application/json').send(cachedBody);
    }

    try {
      const upstream = await fetch(GITHUB_LATEST_URL, {
        headers: {
          'User-Agent': 'rennode-site',
          Accept: 'application/vnd.github+json',
          'X-GitHub-Api-Version': '2022-11-28',
        },
        signal: AbortSignal.timeout(8_000),
      });

      if (!upstream.ok) {
        if (cachedBody) {
          res.setHeader('Cache-Control', 'public, max-age=60');
          res.setHeader('X-Cache-Status', 'STALE');
          return res.type('application/json').send(cachedBody);
        }
        return res.status(502).json({ error: '릴리스 정보를 가져오지 못했습니다.' });
      }

      const text = await upstream.text();
      cachedBody = text;
      cachedAt = now;
      res.setHeader('Cache-Control', 'public, max-age=300');
      res.setHeader('X-Cache-Status', 'MISS');
      return res.type('application/json').send(text);
    } catch {
      if (cachedBody) {
        res.setHeader('Cache-Control', 'public, max-age=60');
        res.setHeader('X-Cache-Status', 'STALE');
        return res.type('application/json').send(cachedBody);
      }
      return res.status(502).json({ error: '릴리스 서버에 연결할 수 없습니다.' });
    }
  });

  return router;
}
