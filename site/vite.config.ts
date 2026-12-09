import { resolve } from 'node:path';
import { defineConfig, type ProxyOptions } from 'vite';

// Mirrors backend API routes during local `npm run dev` / `npm run preview`.
const releaseProxy: Record<string, ProxyOptions> = {
  '/api/release/latest': {
    target: 'https://api.github.com',
    changeOrigin: true,
    rewrite: () => '/repos/verylovefurry/RenNode-Studio/releases/latest',
    headers: { 'User-Agent': 'rennode-site-dev', Accept: 'application/vnd.github+json' },
  },
  '/api': {
    target: 'http://127.0.0.1:8080',
    changeOrigin: false,
  },
};

export default defineConfig({
  base: './',
  server: { proxy: releaseProxy },
  preview: { proxy: releaseProxy },
  build: {
    outDir: 'dist',
    assetsDir: 'assets',
    rollupOptions: {
      input: {
        main: resolve(__dirname, 'index.html'),
        manual: resolve(__dirname, 'manual.html'),
        terms: resolve(__dirname, 'terms.html'),
      },
    },
  },
});
