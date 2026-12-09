export const CLOUD_ADDONS = ['none', 'cloud_basic', 'cloud_team'];

const GB = 1024 * 1024 * 1024;

/**
 * Computes hosting entitlements for a user.
 * Note: Only the project host requires a cloud addon; invited teammates can collaborate on Free plans.
 */
export function getCloudEntitlement(user) {
  const rawAddon = CLOUD_ADDONS.includes(user?.cloud_addon) ? user.cloud_addon : 'none';
  if (user?.role === 'admin' || rawAddon === 'cloud_team') {
    return {
      cloudAddon: rawAddon,
      canHostCloud: true,
      maxMembers: 5,
      maxStorageBytes: 60 * GB,
    };
  }
  if (rawAddon === 'cloud_basic') {
    return {
      cloudAddon: 'cloud_basic',
      canHostCloud: true,
      maxMembers: 2,
      maxStorageBytes: 20 * GB,
    };
  }
  return {
    cloudAddon: 'none',
    canHostCloud: false,
    maxMembers: 0,
    maxStorageBytes: 0,
  };
}

const ALLOWED_PATCH_SECTIONS = new Set([
  'name',
  'updatedAt',
  'characters',
  'backgrounds',
  'audio',
  'videos',
  'variables',
  'settings',
  'uiPresets',
  'plugins',
  'animations',
  'rawFiles',
]);

function mergeEntityArray(existingArr, upserts, deleteIds) {
  const deleteSet = new Set(Array.isArray(deleteIds) ? deleteIds.map(String) : []);
  const upsertMap = new Map();
  if (Array.isArray(upserts)) {
    for (const item of upserts) {
      if (item && typeof item === 'object' && item.id) {
        upsertMap.set(String(item.id), item);
      }
    }
  }

  const out = [];
  const seen = new Set();
  if (Array.isArray(existingArr)) {
    for (const item of existingArr) {
      const id = item && typeof item === 'object' && item.id ? String(item.id) : '';
      if (!id) continue;
      if (deleteSet.has(id)) continue;
      if (upsertMap.has(id)) {
        out.push(upsertMap.get(id));
        seen.add(id);
      } else {
        out.push(item);
        seen.add(id);
      }
    }
  }
  for (const [id, item] of upsertMap.entries()) {
    if (!seen.has(id) && !deleteSet.has(id)) {
      out.push(item);
    }
  }
  return out;
}

const MAX_PATCH_PATHS = 2000;
const MAX_PATH_DEPTH = 24;
const FORBIDDEN_KEYS = new Set(['__proto__', 'constructor', 'prototype']);

/**
 * Applies one fine-grained change. A path step is either an object key (string) or
 * `{ id }`, which selects the array element whose `id` matches. When a step cannot be resolved
 * (for example the element was deleted concurrently) the change is skipped.
 * `{ p, v }` sets the value at the path; `{ p, d: true }` deletes the key or element.
 */
function applyPathChange(doc, change) {
  const path = change?.p;
  if (!Array.isArray(path) || path.length < 2 || path.length > MAX_PATH_DEPTH) return false;
  if (typeof path[0] !== 'string' || !ALLOWED_PATCH_SECTIONS.has(path[0])) return false;
  const isDelete = change.d === true;
  if (!isDelete && !Object.prototype.hasOwnProperty.call(change, 'v')) return false;

  let parent = doc;
  for (let i = 0; i < path.length; i += 1) {
    const step = path[i];
    const last = i === path.length - 1;
    if (typeof step === 'string') {
      if (FORBIDDEN_KEYS.has(step)) return false;
      if (parent === null || typeof parent !== 'object' || Array.isArray(parent)) return false;
      if (last) {
        if (isDelete) delete parent[step];
        else parent[step] = change.v;
        return true;
      }
      if (parent[step] === undefined || parent[step] === null) {
        if (isDelete) return false;
        parent[step] = typeof path[i + 1] === 'string' ? {} : [];
      }
      parent = parent[step];
    } else if (step && typeof step === 'object' && typeof step.id === 'string') {
      if (!Array.isArray(parent)) return false;
      const idx = parent.findIndex((el) => el && typeof el === 'object' && String(el.id) === step.id);
      if (last) {
        if (isDelete) {
          if (idx >= 0) parent.splice(idx, 1);
          return idx >= 0;
        }
        if (idx >= 0) parent[idx] = change.v;
        else parent.push(change.v);
        return true;
      }
      if (idx < 0) return false;
      parent = parent[idx];
    } else {
      return false;
    }
  }
  return false;
}

/**
 * Conflict-free entity-level merge for project.json sections (nodes, edges, scripts, top-level sections).
 */
export function applyProjectDelta(doc, changes) {
  if (!doc || typeof doc !== 'object') return false;
  if (!changes || typeof changes !== 'object') return false;
  let touched = false;

  if (Array.isArray(changes.upsertNodes) || Array.isArray(changes.deleteNodeIds)) {
    doc.nodes = mergeEntityArray(doc.nodes, changes.upsertNodes, changes.deleteNodeIds);
    touched = true;
  }
  if (Array.isArray(changes.upsertEdges) || Array.isArray(changes.deleteEdgeIds)) {
    doc.edges = mergeEntityArray(doc.edges, changes.upsertEdges, changes.deleteEdgeIds);
    touched = true;
  }
  if (Array.isArray(changes.upsertScripts) || Array.isArray(changes.deleteScriptIds)) {
    doc.scripts = mergeEntityArray(doc.scripts, changes.upsertScripts, changes.deleteScriptIds);
    touched = true;
  }
  if (changes.patchSections && typeof changes.patchSections === 'object') {
    for (const [key, val] of Object.entries(changes.patchSections)) {
      if (!ALLOWED_PATCH_SECTIONS.has(key)) continue;
      if (val === undefined) continue;
      doc[key] = val;
      touched = true;
    }
  }
  if (Array.isArray(changes.patchPaths)) {
    for (const change of changes.patchPaths.slice(0, MAX_PATCH_PATHS)) {
      if (applyPathChange(doc, change)) touched = true;
    }
  }
  if (touched) {
    doc.updatedAt = new Date().toISOString();
  }
  return touched;
}
