import { WebSocketServer } from 'ws';
import { applyProjectDelta } from './cloudPlan.js';
import { sha256Hex } from './crypto.js';

const PEER_COLORS = [
  '#4EA8DE',
  '#E07A5F',
  '#81B29A',
  '#F2CC8F',
  '#C77DFF',
  '#FF6B6B',
  '#2EC4B6',
  '#FF9F1C',
];

const SIGNAL_KINDS = new Set([
  'playtest_invite',
  'playtest_join',
  'playtest_leave',
  'playtest_state',
  'playtest_end',
  'summon',
  'summon_reply',
]);
const MAX_SIGNAL_BYTES = 256 * 1024;

function peerColorForUser(userId) {
  const n = Math.abs(Number(userId) || 0);
  return PEER_COLORS[n % PEER_COLORS.length];
}

function sendJson(ws, obj) {
  if (!ws || ws.readyState !== 1) return;
  try {
    ws.send(JSON.stringify(obj));
  } catch {
    // ignore closed sockets
  }
}

export function createCollabHub({ pool, storage }) {
  const wss = new WebSocketServer({ noServer: true, maxPayload: 16 * 1024 * 1024 });
  /** @type {Map<number, Set<import('ws').WebSocket>>} */
  const userSockets = new Map();
  /** @type {Map<string, { projectId: string, snapshotPath: string, doc: any, revision: number, dirty: boolean, flushTimer: any, peers: Map<import('ws').WebSocket, any> }>} */
  const rooms = new Map();

  function addUserSocket(userId, ws) {
    const uid = Number(userId);
    let set = userSockets.get(uid);
    if (!set) {
      set = new Set();
      userSockets.set(uid, set);
    }
    set.add(ws);
  }

  function removeUserSocket(userId, ws) {
    const uid = Number(userId);
    const set = userSockets.get(uid);
    if (!set) return;
    set.delete(ws);
    if (set.size === 0) userSockets.delete(uid);
  }

  function notifyUser(userId, event) {
    const set = userSockets.get(Number(userId));
    if (!set) return;
    for (const ws of set) sendJson(ws, event);
  }

  function getOnlineUsers(projectId) {
    const room = rooms.get(projectId);
    if (!room) return [];
    const seen = new Map();
    for (const peer of room.peers.values()) {
      if (!seen.has(peer.userId)) {
        seen.set(peer.userId, { userId: peer.userId, username: peer.username, nickname: peer.nickname, color: peer.color });
      }
    }
    return [...seen.values()];
  }

  function snapshotPeers(room) {
    return [...room.peers.values()].map((p) => ({ ...p }));
  }

  function broadcastToProject(projectId, event, excludeWs = null) {
    const room = rooms.get(projectId);
    if (!room) return;
    for (const ws of room.peers.keys()) {
      if (ws !== excludeWs) sendJson(ws, event);
    }
  }

  async function flushRoom(room) {
    if (!room || !room.dirty) return;
    if (room.flushTimer) {
      clearTimeout(room.flushTimer);
      room.flushTimer = null;
    }
    room.dirty = false;
    try {
      const jsonText = JSON.stringify(room.doc);
      const snapshotBytes = await storage.putBytes(room.snapshotPath, Buffer.from(jsonText, 'utf8'));
      const assetSumRes = await pool.query(
        'SELECT COALESCE(SUM(size_bytes), 0)::bigint AS total FROM cloud_project_assets WHERE project_id = $1',
        [room.projectId],
      );
      const assetBytes = Number(assetSumRes.rows[0]?.total || 0);
      const totalBytes = snapshotBytes + assetBytes;
      await pool.query(
        'UPDATE cloud_projects SET revision = $2, name = $3, storage_bytes = $4, updated_at = NOW() WHERE id = $1',
        [room.projectId, room.revision, String(room.doc?.name || 'Untitled').slice(0, 120), totalBytes],
      );
    } catch (err) {
      room.dirty = true;
      console.error('[collab-ws] flushRoom error:', err?.message || err);
    }
  }

  function scheduleFlush(room) {
    room.dirty = true;
    if (room.flushTimer) return;
    room.flushTimer = setTimeout(() => {
      room.flushTimer = null;
      flushRoom(room).catch(() => {});
    }, 1500);
    if (room.flushTimer.unref) room.flushTimer.unref();
  }

  async function ensureRoomLoaded(projectId) {
    let room = rooms.get(projectId);
    if (room) return room;
    const pRes = await pool.query(
      'SELECT id, name, revision, snapshot_path FROM cloud_projects WHERE id = $1 LIMIT 1',
      [projectId],
    );
    const row = pRes.rows[0];
    if (!row) return null;
    const doc = (await storage.getJson(row.snapshot_path)) || { id: row.id, name: row.name, nodes: [], edges: [], scripts: [] };
    room = {
      projectId: row.id,
      snapshotPath: row.snapshot_path,
      doc,
      revision: Number(row.revision || 1),
      dirty: false,
      flushTimer: null,
      peers: new Map(),
    };
    rooms.set(projectId, room);
    return room;
  }

  async function leaveCurrentRoom(ws) {
    const projectId = ws.currentProjectId;
    if (!projectId) return;
    ws.currentProjectId = null;
    const room = rooms.get(projectId);
    if (!room) return;
    const peer = room.peers.get(ws);
    room.peers.delete(ws);
    if (peer) {
      broadcastToProject(projectId, {
        type: 'peer_left',
        projectId,
        userId: peer.userId,
        username: peer.username,
      });
    }
    if (room.peers.size === 0) {
      await flushRoom(room);
      rooms.delete(projectId);
    }
  }

  async function syncSnapshotFromRest(projectId, newDoc, newRevision) {
    const room = rooms.get(projectId);
    if (!room) return;
    room.doc = newDoc;
    room.revision = Number(newRevision);
    room.dirty = false;
    if (room.flushTimer) {
      clearTimeout(room.flushTimer);
      room.flushTimer = null;
    }
    broadcastToProject(projectId, {
      type: 'doc_sync',
      projectId,
      revision: room.revision,
      projectJson: newDoc,
    });
  }

  async function kickUserFromProject(projectId, targetUserId, reason = 'removed') {
    const room = rooms.get(projectId);
    if (!room) return;
    const toRemove = [];
    for (const [sock, peer] of room.peers.entries()) {
      if (Number(peer.userId) === Number(targetUserId)) {
        toRemove.push(sock);
      }
    }
    for (const sock of toRemove) {
      sendJson(sock, { type: 'kicked', projectId, reason });
      await leaveCurrentRoom(sock);
    }
  }

  async function closeProjectRoom(projectId) {
    const room = rooms.get(projectId);
    if (!room) return;
    if (room.flushTimer) {
      clearTimeout(room.flushTimer);
      room.flushTimer = null;
    }
    for (const sock of [...room.peers.keys()]) {
      sock.currentProjectId = null;
      sendJson(sock, { type: 'kicked', projectId, reason: 'deleted' });
    }
    room.peers.clear();
    rooms.delete(projectId);
  }

  wss.on('connection', (ws, _req, user) => {
    ws.authUser = {
      id: Number(user.id),
      username: user.username,
      nickname: user.nickname || null,
      color: peerColorForUser(user.id),
    };
    ws.currentProjectId = null;
    addUserSocket(ws.authUser.id, ws);
    sendJson(ws, { type: 'hello', userId: ws.authUser.id, username: ws.authUser.username, nickname: ws.authUser.nickname, color: ws.authUser.color });

    ws.on('message', async (raw) => {
      let msg;
      try {
        msg = JSON.parse(raw.toString('utf8'));
      } catch {
        sendJson(ws, { type: 'error', error: '잘못된 WebSocket JSON 메시지입니다.' });
        return;
      }
      const type = String(msg?.type || '');
      try {
        if (type === 'ping') {
          sendJson(ws, { type: 'pong' });
          return;
        }
        if (type === 'leave') {
          await leaveCurrentRoom(ws);
          return;
        }
        if (type === 'join') {
          const projectId = String(msg.projectId || '').trim();
          if (!projectId) {
            sendJson(ws, { type: 'error', error: 'projectId가 필요합니다.' });
            return;
          }
          // Membership check: both host and Free-plan invited editors are allowed!
          const mRes = await pool.query(
            'SELECT role FROM cloud_project_members WHERE project_id = $1 AND user_id = $2 LIMIT 1',
            [projectId, ws.authUser.id],
          );
          if (mRes.rows.length === 0) {
            sendJson(ws, { type: 'error', code: 'FORBIDDEN', error: '이 클라우드 프로젝트에 참여 권한이 없습니다.' });
            return;
          }
          await leaveCurrentRoom(ws);
          const room = await ensureRoomLoaded(projectId);
          if (!room) {
            sendJson(ws, { type: 'error', code: 'NOT_FOUND', error: '클라우드 프로젝트를 찾을 수 없습니다.' });
            return;
          }
          const peer = {
            userId: ws.authUser.id,
            username: ws.authUser.username,
            nickname: ws.authUser.nickname,
            color: ws.authUser.color,
            role: mRes.rows[0].role,
            tab: 'graph',
            scriptId: '',
            cursorX: 0,
            cursorY: 0,
            hasCursor: false,
            selectedNodeId: '',
            guiPresetId: '',
            guiScreen: 'title',
            guiSelectedId: '',
          };
          ws.currentProjectId = projectId;
          room.peers.set(ws, peer);
          sendJson(ws, {
            type: 'room_state',
            projectId,
            revision: room.revision,
            peers: snapshotPeers(room).filter((p) => p.userId !== ws.authUser.id),
            // Clients send per-leaf patchPaths and room signals only to servers that list them here.
            features: ['patchPaths', 'signal'],
          });
          broadcastToProject(projectId, { type: 'peer_joined', projectId, peer }, ws);
          return;
        }

        const projectId = String(msg.projectId || ws.currentProjectId || '').trim();
        if (!projectId || ws.currentProjectId !== projectId) return;
        const room = rooms.get(projectId);
        if (!room) return;
        const peer = room.peers.get(ws);
        if (!peer) return;

        if (type === 'presence') {
          if (typeof msg.tab === 'string') peer.tab = msg.tab.slice(0, 16);
          if (typeof msg.scriptId === 'string') peer.scriptId = msg.scriptId.slice(0, 128);
          if (typeof msg.cursorX === 'number' && Number.isFinite(msg.cursorX)) peer.cursorX = msg.cursorX;
          if (typeof msg.cursorY === 'number' && Number.isFinite(msg.cursorY)) peer.cursorY = msg.cursorY;
          if (typeof msg.hasCursor === 'boolean') peer.hasCursor = msg.hasCursor;
          // Pointer velocity shapes the curve teammates draw between samples. Senders that omit it get the
          // fields cleared, so receivers fall back to estimating velocity instead of using a stale one.
          const finite = (v) => typeof v === 'number' && Number.isFinite(v);
          if (finite(msg.cursorVX) && finite(msg.cursorVY)) {
            peer.cursorVX = Math.max(-1e6, Math.min(1e6, msg.cursorVX));
            peer.cursorVY = Math.max(-1e6, Math.min(1e6, msg.cursorVY));
          } else {
            delete peer.cursorVX;
            delete peer.cursorVY;
          }
          if (typeof msg.selectedNodeId === 'string') peer.selectedNodeId = msg.selectedNodeId.slice(0, 128);
          if (typeof msg.guiPresetId === 'string') peer.guiPresetId = msg.guiPresetId.slice(0, 128);
          if (typeof msg.guiScreen === 'string') peer.guiScreen = msg.guiScreen.slice(0, 64);
          if (typeof msg.guiSelectedId === 'string') peer.guiSelectedId = msg.guiSelectedId.slice(0, 128);

          broadcastToProject(projectId, { type: 'presence', projectId, peer: { ...peer } }, ws);
          return;
        }

        if (type === 'signal') {
          // Transient, unpersisted room events: shared playtest view and teammate summons.
          const kind = String(msg.kind || '');
          if (!SIGNAL_KINDS.has(kind)) return;
          const payload = msg.payload && typeof msg.payload === 'object' ? msg.payload : {};
          if (JSON.stringify(payload).length > MAX_SIGNAL_BYTES) {
            sendJson(ws, { type: 'error', error: '실시간 신호 데이터가 너무 큽니다.' });
            return;
          }
          const event = {
            type: 'signal',
            projectId,
            kind,
            fromUserId: ws.authUser.id,
            fromUsername: ws.authUser.username,
            fromNickname: ws.authUser.nickname || null,
            fromColor: ws.authUser.color,
            payload,
          };
          const toUserId = Number(msg.toUserId || 0);
          for (const [peerWs, p] of room.peers.entries()) {
            if (peerWs === ws) continue;
            if (toUserId && p.userId !== toUserId) continue;
            sendJson(peerWs, event);
          }
          return;
        }

        if (type === 'op') {
          const changes = msg.changes;
          const applied = applyProjectDelta(room.doc, changes);
          if (applied) {
            room.revision += 1;
            scheduleFlush(room);
            broadcastToProject(
              projectId,
              {
                type: 'op_applied',
                projectId,
                revision: room.revision,
                senderUserId: ws.authUser.id,
                senderUsername: ws.authUser.username,
                changes,
              },
              ws,
            );
          }
          sendJson(ws, {
            type: 'op_ack',
            projectId,
            opId: String(msg.opId || ''),
            revision: room.revision,
          });
        }
      } catch (err) {
        console.error('[collab-ws] message error:', err?.message || err);
        sendJson(ws, { type: 'error', error: '실시간 동기화 처리 중 오류가 발생했습니다.' });
      }
    });

    ws.on('close', () => {
      removeUserSocket(ws.authUser.id, ws);
      leaveCurrentRoom(ws).catch(() => {});
    });
  });

  function extractTokenFromUpgrade(req) {
    const auth = req.headers.authorization || '';
    if (auth.startsWith('Bearer ')) {
      const tok = auth.slice(7).trim();
      if (tok) return tok;
    }
    try {
      const u = new URL(req.url || '/', 'http://localhost');
      const tok = u.searchParams.get('token');
      if (tok) return tok.trim();
    } catch {
      // ignore
    }
    return '';
  }

  function attachToServer(httpServer) {
    httpServer.on('upgrade', async (req, socket, head) => {
      let pathname = '/';
      try {
        pathname = new URL(req.url || '/', 'http://localhost').pathname;
      } catch {
        socket.destroy();
        return;
      }
      if (pathname !== '/ws/collab') {
        socket.write('HTTP/1.1 404 Not Found\r\n\r\n');
        socket.destroy();
        return;
      }

      const token = extractTokenFromUpgrade(req);
      if (!token) {
        socket.write('HTTP/1.1 401 Unauthorized\r\n\r\n');
        socket.destroy();
        return;
      }

      try {
        const tokenHash = sha256Hex(token);
        const res = await pool.query(
          `SELECT u.id, u.username, u.nickname
             FROM sessions s
             JOIN users u ON u.id = s.user_id
            WHERE s.token_hash = $1 AND s.expires_at > NOW()
            LIMIT 1`,
          [tokenHash],
        );
        const user = res.rows[0];
        if (!user) {
          socket.write('HTTP/1.1 401 Unauthorized\r\n\r\n');
          socket.destroy();
          return;
        }
        wss.handleUpgrade(req, socket, head, (ws) => {
          wss.emit('connection', ws, req, user);
        });
      } catch (err) {
        console.error('[collab-ws] upgrade error:', err?.message || err);
        socket.write('HTTP/1.1 500 Internal Server Error\r\n\r\n');
        socket.destroy();
      }
    });
  }

  // A nickname change reaches open sessions at once: later signals carry it, and teammates' peer lists update.
  function updateUserNickname(userId, nickname) {
    const set = userSockets.get(Number(userId));
    if (!set) return;
    for (const ws of set) {
      ws.authUser.nickname = nickname || null;
      const room = ws.currentProjectId ? rooms.get(ws.currentProjectId) : null;
      const peer = room?.peers.get(ws);
      if (!peer) continue;
      peer.nickname = nickname || null;
      for (const other of room.peers.keys()) {
        if (!set.has(other)) sendJson(other, { type: 'presence', projectId: ws.currentProjectId, peer: { ...peer } });
      }
    }
  }

  async function close() {
    for (const room of rooms.values()) {
      await flushRoom(room);
    }
    rooms.clear();
    userSockets.clear();
    await new Promise((resolve) => wss.close(() => resolve()));
  }

  return {
    attachToServer,
    notifyUser,
    broadcastToProject,
    getOnlineUsers,
    syncSnapshotFromRest,
    kickUserFromProject,
    closeProjectRoom,
    updateUserNickname,
    close,
  };
}
