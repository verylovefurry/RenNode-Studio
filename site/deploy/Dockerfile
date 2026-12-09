FROM node:22-alpine

WORKDIR /app

COPY server/package.json server/package-lock.json ./server/
RUN npm ci --omit=dev --prefix ./server --no-audit --no-fund

COPY server/db ./server/db
COPY server/src ./server/src
COPY dist ./dist

RUN mkdir -p /data/cloud && chown -R node:node /app /data/cloud

ENV NODE_ENV=production \
    PORT=8080 \
    HOST=0.0.0.0 \
    STATIC_DIR=/app/dist

USER node
EXPOSE 8080

CMD ["node", "server/src/index.js"]
