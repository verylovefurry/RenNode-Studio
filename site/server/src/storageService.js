import crypto from 'node:crypto';
import fs from 'node:fs/promises';
import path from 'node:path';
import { safeResolveUnder } from './middleware.js';

/**
 * Storage abstraction backed by a VPS local disk volume.
 * Designed with simple key/bytes methods so switching to Cloudflare R2 (S3) later requires no route changes.
 */
export function createLocalDiskStorage(rootDir) {
  const root = path.resolve(rootDir);

  function resolveKey(key) {
    const clean = String(key || '').replace(/\\/g, '/').replace(/^\/+/, '');
    if (!clean || clean.includes('\0')) throw new Error('INVALID_STORAGE_KEY');
    const { badEncoding, filePath } = safeResolveUnder(root, '/' + clean);
    if (badEncoding || !filePath) throw new Error('INVALID_STORAGE_KEY');
    return filePath;
  }

  return {
    rootDir: root,

    async putBytes(key, buf) {
      const target = resolveKey(key);
      await fs.mkdir(path.dirname(target), { recursive: true });
      const data = Buffer.isBuffer(buf) ? buf : Buffer.from(buf);
      const tmp = `${target}.${crypto.randomUUID()}.tmp`;
      await fs.writeFile(tmp, data);
      await fs.rename(tmp, target);
      return data.length;
    },

    async getBytes(key) {
      const target = resolveKey(key);
      try {
        return await fs.readFile(target);
      } catch (err) {
        if (err && err.code === 'ENOENT') return null;
        throw err;
      }
    },

    async deleteKey(key) {
      const target = resolveKey(key);
      try {
        await fs.unlink(target);
      } catch (err) {
        if (!err || err.code !== 'ENOENT') throw err;
      }
    },

    async deletePrefix(prefix) {
      const clean = String(prefix || '').replace(/\\/g, '/').replace(/^\/+|\/+$/g, '');
      if (!clean) return;
      const target = resolveKey(clean);
      await fs.rm(target, { recursive: true, force: true });
    },

    async putJson(key, obj) {
      const text = typeof obj === 'string' ? obj : JSON.stringify(obj);
      return this.putBytes(key, Buffer.from(text, 'utf8'));
    },

    async getJson(key) {
      const buf = await this.getBytes(key);
      if (!buf) return null;
      return JSON.parse(buf.toString('utf8'));
    },
  };
}
