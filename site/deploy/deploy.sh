#!/usr/bin/env bash
# Build the site and ship it to the VPS as the `rennode` static container.
# Usage (Git Bash):  DEPLOY_HOST=root@<tailscale-ip> ./deploy/deploy.sh
set -euo pipefail

: "${DEPLOY_HOST:?Set DEPLOY_HOST, for example root@<tailscale-ip>}"
REMOTE_DIR=/srv/sites/rennode

cd "$(dirname "$0")/.."
npm run build

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

# CSP hashes for the inline bootstrap scripts Vite leaves in the HTML pages.
HASHES=$(node -e '
const fs = require("fs"), crypto = require("crypto");
const out = new Set();
for (const f of ["dist/index.html", "dist/manual.html", "dist/terms.html"]) {
  const html = fs.readFileSync(f, "utf8");
  for (const m of html.matchAll(/<script(?![^>]*\bsrc=)[^>]*>([\s\S]*?)<\/script>/g))
    out.add("'"'"'sha256-" + crypto.createHash("sha256").update(m[1]).digest("base64") + "'"'"'");
}
process.stdout.write([...out].join(" "));
')

cp deploy/Dockerfile deploy/docker-compose.yml deploy/site.conf "$STAGE/"
sed "s|__SCRIPT_HASHES__|${HASHES}|" deploy/security-headers.conf > "$STAGE/security-headers.conf"
cp -r dist "$STAGE/dist"
# Backend sources for the Node image (node_modules are installed inside the image).
mkdir -p "$STAGE/server"
cp server/package.json server/package-lock.json "$STAGE/server/"
cp -r server/db server/src "$STAGE/server/"
# Installers are served from GitHub releases, not from this site.
rm -rf "$STAGE/dist/downloads"

tar -C "$STAGE" -czf - . | ssh "$DEPLOY_HOST" "set -e
  mkdir -p $REMOTE_DIR
  rm -rf $REMOTE_DIR/dist $REMOTE_DIR/server
  tar -xzf - -C $REMOTE_DIR
  find $REMOTE_DIR ! -name .env -exec chown root:docker {} +
  find $REMOTE_DIR -type d -exec chmod 755 {} +
  find $REMOTE_DIR -type f ! -name .env -exec chmod 644 {} +
  cd $REMOTE_DIR
  docker compose up -d --build"

echo "Deployed to $DEPLOY_HOST:$REMOTE_DIR"
