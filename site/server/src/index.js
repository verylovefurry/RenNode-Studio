import { createApp } from './app.js';
import { createBrevoMailer } from './brevo.js';
import { createCollabHub } from './collabWs.js';
import { loadConfig } from './config.js';
import { applyOwnerAccount, cleanupExpired, createPool, ensureSchema } from './db.js';
import { createLocalDiskStorage } from './storageService.js';

const cfg = loadConfig(process.env);
const pool = createPool(cfg.databaseUrl);
const mailer = createBrevoMailer(cfg.brevo);
const storage = createLocalDiskStorage(cfg.cloudStorageDir);
const collabHub = createCollabHub({ pool, storage, cfg });

async function start() {
  await ensureSchema(pool);
  await applyOwnerAccount(pool, { username: cfg.ownerUsername, nickname: cfg.ownerNickname });
  await cleanupExpired(pool);

  const cleanupTimer = setInterval(() => {
    cleanupExpired(pool).catch((err) => console.error('[cleanup] failed:', err?.message || err));
  }, 60 * 60 * 1000);
  cleanupTimer.unref();

  const app = createApp({ pool, cfg, mailer, storage, collabHub });
  const server = app.listen(cfg.port, cfg.host, () => {
    console.log(`[rennode-server] listening on http://${cfg.host}:${cfg.port} (prod=${cfg.isProd}, brevo=${mailer.isConfigured}, cloudDir=${storage.rootDir})`);
  });
  collabHub.attachToServer(server);

  const shutdown = (sig) => {
    console.log(`[rennode-server] received ${sig}, shutting down...`);
    clearInterval(cleanupTimer);
    collabHub
      .close()
      .catch(() => {})
      .finally(() => {
        server.close(() => {
          pool
            .end()
            .catch(() => {})
            .finally(() => process.exit(0));
        });
      });
  };
  process.on('SIGTERM', () => shutdown('SIGTERM'));
  process.on('SIGINT', () => shutdown('SIGINT'));
}

start().catch((err) => {
  console.error('[rennode-server] fatal boot error:', err);
  process.exit(1);
});
