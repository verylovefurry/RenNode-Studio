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
  if (touched) {
    doc.updatedAt = new Date().toISOString();
  }
  return touched;
}
