#include "CollabClient.h"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>

#include "Net.h"
#include "Sdk.h"
#include "Utf.h"

namespace {

std::string UrlEncode(const std::string& s) {
  static const char kHex[] = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : s) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
        c == '~' || c == '/') {
      out.push_back(static_cast<char>(c));
    } else {
      out.push_back('%');
      out.push_back(kHex[(c >> 4) & 0x0F]);
      out.push_back(kHex[c & 0x0F]);
    }
  }
  return out;
}

std::wstring ExtractErr(const std::string& body, int status) {
  Json j;
  if (Json::Parse(body, j) && j.isObject()) {
    std::string e = j["error"].str();
    if (!e.empty()) return Widen(e);
  }
  return tx("서버 오류가 발생했습니다 ({0}).", {std::to_wstring(status)});
}

RemotePeer ParsePeer(const Json& j) {
  RemotePeer p;
  p.userId = static_cast<int64_t>(j["userId"].asNumber(0));
  p.username = j["username"].str();
  p.nickname = j["nickname"].str();
  p.color = j["color"].str("#4EA8DE");
  p.tab = j["tab"].str("graph");
  p.scriptId = j["scriptId"].str();
  p.cursorX = static_cast<float>(j["cursorX"].asNumber(0));
  p.cursorY = static_cast<float>(j["cursorY"].asNumber(0));
  p.hasCursor = j["hasCursor"].asBool(false);
  const Json* jvx = j.find("cursorVX");
  const Json* jvy = j.find("cursorVY");
  if (jvx && jvy && jvx->type() == Json::Type::Number && jvy->type() == Json::Type::Number) {
    p.cursorVX = static_cast<float>(jvx->asNumber());
    p.cursorVY = static_cast<float>(jvy->asNumber());
    p.hasVelocity = std::isfinite(p.cursorVX) && std::isfinite(p.cursorVY);
  }
  p.selectedNodeId = j["selectedNodeId"].str();
  p.guiPresetId = j["guiPresetId"].str();
  p.guiScreen = j["guiScreen"].str();
  p.guiSelectedId = j["guiSelectedId"].str();
  return p;
}

NotificationItem ParseNotif(const Json& n) {
  NotificationItem item;
  item.id = static_cast<int64_t>(n["id"].asNumber(0));
  item.type = n["type"].str();
  item.title = n["title"].str();
  item.body = n["body"].str();
  const Json& pl = n["payload"];
  if (pl.isObject()) {
    item.invitationId = static_cast<int64_t>(pl["invitationId"].asNumber(0));
    item.projectId = pl["projectId"].str();
    item.projectName = pl["projectName"].str();
    item.inviterUsername = pl["inviterUsername"].str();
  }
  item.invitationStatus = n["invitationStatus"].str();
  item.isRead = n["isRead"].asBool(false);
  item.createdAt = n["createdAt"].str();
  return item;
}

void DiffEntityArray(const Json& beforeArr, const Json& afterArr, Json& upsertsOut, Json& deletesOut, bool& anyChange) {
  std::unordered_map<std::string, const Json*> beforeMap;
  std::unordered_map<std::string, std::string> beforeSerialized;
  for (const Json& it : beforeArr.items()) {
    std::string id = it["id"].str();
    if (id.empty()) continue;
    beforeMap[id] = &it;
    beforeSerialized[id] = it.Dump(-1);
  }
  std::unordered_set<std::string> afterIds;
  for (const Json& it : afterArr.items()) {
    std::string id = it["id"].str();
    if (id.empty()) continue;
    afterIds.insert(id);
    std::string s = it.Dump(-1);
    auto bit = beforeSerialized.find(id);
    if (bit == beforeSerialized.end() || bit->second != s) {
      upsertsOut.push(it);
      anyChange = true;
    }
  }
  for (const auto& kv : beforeMap) {
    if (!afterIds.count(kv.first)) {
      deletesOut.push(Json::String(kv.first));
      anyChange = true;
    }
  }
}

void ApplyEntityArray(Json& targetParent, const char* fieldName, const Json& upserts, const Json& deleteIds, bool& touched) {
  bool hasUp = upserts.isArray() && !upserts.items().empty();
  bool hasDel = deleteIds.isArray() && !deleteIds.items().empty();
  if (!hasUp && !hasDel) return;

  std::unordered_set<std::string> delSet;
  if (hasDel) {
    for (const Json& idv : deleteIds.items()) delSet.insert(idv.str());
  }
  std::unordered_map<std::string, Json> upMap;
  std::vector<std::string> upOrder;
  if (hasUp) {
    for (const Json& it : upserts.items()) {
      std::string id = it["id"].str();
      if (id.empty()) continue;
      if (!upMap.count(id)) upOrder.push_back(id);
      upMap[id] = it;
    }
  }

  Json out = Json::Array();
  std::unordered_set<std::string> seen;
  for (const Json& item : targetParent[fieldName].items()) {
    std::string id = item["id"].str();
    if (id.empty()) continue;
    if (delSet.count(id)) continue;
    auto uit = upMap.find(id);
    if (uit != upMap.end()) {
      out.push(uit->second);
      seen.insert(id);
    } else {
      out.push(item);
      seen.insert(id);
    }
  }
  for (const std::string& id : upOrder) {
    if (!seen.count(id) && !delSet.count(id)) {
      out.push(upMap[id]);
    }
  }
  targetParent.set(fieldName, std::move(out));
  touched = true;
}

}  // namespace

uint32_t ParsePeerColorArgb(const std::string& hex, uint8_t alpha) {
  unsigned r = 0x4E, g = 0xA8, b = 0xDE;
  if (hex.size() >= 7 && hex[0] == '#') {
    sscanf_s(hex.c_str() + 1, "%02x%02x%02x", &r, &g, &b);
  }
  return (static_cast<uint32_t>(alpha) << 24) | ((r & 0xFFu) << 16) | ((g & 0xFFu) << 8) | (b & 0xFFu);
}

bool LoadCloudLink(const AppPaths& paths, const std::string& localProjectId, CloudLinkInfo& out) {
  out = CloudLinkInfo{};
  if (localProjectId.empty()) return false;
  Json cfg = ReadConfig(paths);
  const Json* links = cfg.find("cloudLinks");
  if (!links || !links->isObject()) return false;
  const Json* entry = links->find(localProjectId);
  if (!entry || !entry->isObject()) return false;
  out.cloudProjectId = (*entry)["cloudProjectId"].str();
  out.role = (*entry)["role"].str("owner");
  out.localSaveEnabled = (*entry)["localSaveEnabled"].asBool(true);
  out.lastRevision = static_cast<int64_t>((*entry)["lastRevision"].asNumber(1));
  return !out.cloudProjectId.empty();
}

bool SaveCloudLink(const AppPaths& paths, const std::string& localProjectId, const CloudLinkInfo& info) {
  if (localProjectId.empty() || info.cloudProjectId.empty()) return false;
  Json cfg = ReadConfig(paths);
  if (!cfg.isObject()) cfg = Json::Object();
  Json* links = cfg.find("cloudLinks");
  if (!links || !links->isObject()) links = &cfg.set("cloudLinks", Json::Object());
  Json entry = Json::Object();
  entry.set("cloudProjectId", Json::String(info.cloudProjectId));
  entry.set("role", Json::String(info.role));
  entry.set("localSaveEnabled", Json::Bool(info.localSaveEnabled));
  entry.set("lastRevision", Json::Number(static_cast<double>(info.lastRevision)));
  links->set(localProjectId, std::move(entry));
  WriteConfig(paths, cfg);
  return true;
}

bool RemoveCloudLink(const AppPaths& paths, const std::string& localProjectId) {
  if (localProjectId.empty()) return false;
  Json cfg = ReadConfig(paths);
  Json* links = cfg.find("cloudLinks");
  if (!links || !links->isObject()) return true;
  links->erase(localProjectId);
  WriteConfig(paths, cfg);
  return true;
}

std::string FindLocalProjectByCloudId(const AppPaths& paths, const std::string& cloudProjectId) {
  if (cloudProjectId.empty()) return "";
  Json cfg = ReadConfig(paths);
  const Json* links = cfg.find("cloudLinks");
  if (!links || !links->isObject()) return "";
  for (const auto& kv : links->members()) {
    if (kv.second.isObject() && kv.second["cloudProjectId"].str() == cloudProjectId) {
      return kv.first;
    }
  }
  return "";
}

namespace {
// ---- Fine-grained path deltas -------------------------------------------------------------------
// A path step is an object key (string) or {"id": "..."} selecting the array element with that id.
// Two people editing different leaves (e.g. dragging two layers of one GUI preset) produce disjoint
// paths, so neither edit overwrites the other.

constexpr size_t kMaxPathChangesPerSection = 1500;
constexpr size_t kMaxPathDepth = 24;

bool JsonEqual(const Json& a, const Json& b) {
  if (a.type() != b.type()) return false;
  switch (a.type()) {
    case Json::Type::Null: return true;
    case Json::Type::Bool: return a.asBool() == b.asBool();
    case Json::Type::Number: return a.asNumber() == b.asNumber();
    case Json::Type::String: return a.asString() == b.asString();
    case Json::Type::Array: {
      if (a.size() != b.size()) return false;
      for (size_t i = 0; i < a.size(); ++i)
        if (!JsonEqual(a.items()[i], b.items()[i])) return false;
      return true;
    }
    case Json::Type::Object: {
      if (a.members().size() != b.members().size()) return false;
      for (const auto& m : a.members()) {
        const Json* other = b.find(m.first);
        if (!other || !JsonEqual(m.second, *other)) return false;
      }
      return true;
    }
  }
  return false;
}

// True when every element is an object with a unique, non-empty string id.
bool IdsOf(const Json& arr, std::vector<std::string>& ids) {
  ids.clear();
  if (!arr.isArray()) return false;
  std::unordered_set<std::string> seen;
  for (const Json& el : arr.items()) {
    const Json* id = el.isObject() ? el.find("id") : nullptr;
    if (!id || !id->isString() || id->asString().empty() || !seen.insert(id->asString()).second) return false;
    ids.push_back(id->asString());
  }
  return true;
}

Json IdStep(const std::string& id) {
  Json s = Json::Object();
  s.set("id", Json::String(id));
  return s;
}

void EmitSet(const Json& path, const Json& value, Json& out) {
  Json c = Json::Object();
  c.set("p", path);
  c.set("v", value);
  out.push(std::move(c));
}

void EmitDelete(const Json& path, Json& out) {
  Json c = Json::Object();
  c.set("p", path);
  c.set("d", Json::Bool(true));
  out.push(std::move(c));
}

void DiffPaths(const Json& before, const Json& after, Json& path, Json& out) {
  if (JsonEqual(before, after)) return;
  if (path.size() < kMaxPathDepth) {
    if (before.isObject() && after.isObject()) {
      for (const auto& m : after.members()) {
        path.push(Json::String(m.first));
        if (const Json* bv = before.find(m.first)) DiffPaths(*bv, m.second, path, out);
        else EmitSet(path, m.second, out);
        path.items().pop_back();
      }
      for (const auto& m : before.members()) {
        if (after.find(m.first)) continue;
        path.push(Json::String(m.first));
        EmitDelete(path, out);
        path.items().pop_back();
      }
      return;
    }
    std::vector<std::string> bIds, aIds;
    if (IdsOf(before, bIds) && IdsOf(after, aIds) && !aIds.empty() && bIds == aIds) {
      for (size_t i = 0; i < aIds.size(); ++i) {
        path.push(IdStep(aIds[i]));
        DiffPaths(before.items()[i], after.items()[i], path, out);
        path.items().pop_back();
      }
      return;
    }
  }
  EmitSet(path, after, out);  // membership/order changed, or a leaf value
}

bool ApplyPathChange(Json& doc, const Json& change) {
  const Json& path = change["p"];
  if (!path.isArray() || path.size() < 2 || path.size() > kMaxPathDepth || !path[size_t(0)].isString()) return false;
  bool isDelete = change["d"].asBool(false);
  const Json* value = change.find("v");
  if (!isDelete && !value) return false;

  Json* parent = &doc;
  for (size_t i = 0; i < path.size(); ++i) {
    const Json& step = path[i];
    bool last = i + 1 == path.size();
    if (step.isString()) {
      const std::string& key = step.asString();
      if (!parent->isObject()) return false;
      if (last) {
        if (isDelete) return parent->erase(key);
        parent->set(key, *value);
        return true;
      }
      Json* next = parent->find(key);
      if (!next || next->isNull()) {
        if (isDelete) return false;
        next = &parent->set(key, path[i + 1].isString() ? Json::Object() : Json::Array());
      }
      parent = next;
    } else if (step.isObject() && step["id"].isString()) {
      if (!parent->isArray()) return false;
      const std::string& id = step["id"].asString();
      auto& arr = parent->items();
      auto it = std::find_if(arr.begin(), arr.end(), [&](const Json& el) { return el.isObject() && el["id"].str() == id; });
      if (last) {
        if (isDelete) {
          if (it == arr.end()) return false;
          arr.erase(it);
          return true;
        }
        if (it != arr.end()) *it = *value;
        else arr.push_back(*value);
        return true;
      }
      if (it == arr.end()) return false;  // element removed concurrently: drop the change
      parent = &*it;
    } else {
      return false;
    }
  }
  return false;
}
}  // namespace

bool ComputeProjectDelta(const Json& before, const Json& after, Json& deltaOut, bool allowPaths) {
  deltaOut = Json::Object();
  if (!before.isObject() || !after.isObject()) return false;
  bool changed = false;

  Json upN = Json::Array(), delN = Json::Array();
  DiffEntityArray(before["nodes"], after["nodes"], upN, delN, changed);
  if (!upN.items().empty()) deltaOut.set("upsertNodes", std::move(upN));
  if (!delN.items().empty()) deltaOut.set("deleteNodeIds", std::move(delN));

  Json upE = Json::Array(), delE = Json::Array();
  DiffEntityArray(before["edges"], after["edges"], upE, delE, changed);
  if (!upE.items().empty()) deltaOut.set("upsertEdges", std::move(upE));
  if (!delE.items().empty()) deltaOut.set("deleteEdgeIds", std::move(delE));

  Json upS = Json::Array(), delS = Json::Array();
  DiffEntityArray(before["scripts"], after["scripts"], upS, delS, changed);
  if (!upS.items().empty()) deltaOut.set("upsertScripts", std::move(upS));
  if (!delS.items().empty()) deltaOut.set("deleteScriptIds", std::move(delS));

  static const char* kSections[] = {"name",     "characters", "backgrounds", "audio",    "videos",
                                    "variables","settings",   "uiPresets",   "plugins",  "animations",
                                    "rawFiles"};
  Json patch = Json::Object();
  Json paths = Json::Array();
  bool anyPatch = false;
  for (const char* k : kSections) {
    const Json* bv = before.find(k);
    const Json* av = after.find(k);
    if (!av || (bv && JsonEqual(*bv, *av))) continue;
    changed = true;
    // Prefer per-leaf paths so concurrent edits inside one section merge; fall back to replacing the
    // whole section when it is new, not a container, or the change is too large to list.
    Json sectionPaths = Json::Array();
    bool whole = !bv || !allowPaths;
    if (!whole) {
      Json path = Json::Array();
      path.push(Json::String(k));
      DiffPaths(*bv, *av, path, sectionPaths);
      whole = sectionPaths.size() > kMaxPathChangesPerSection;
      for (const Json& c : sectionPaths.items())
        if (c["p"].size() < 2) whole = true;
    }
    if (whole) {
      patch.set(k, *av);
      anyPatch = true;
    } else {
      for (Json& c : sectionPaths.items()) paths.push(std::move(c));
    }
  }
  if (anyPatch) deltaOut.set("patchSections", std::move(patch));
  if (paths.size()) deltaOut.set("patchPaths", std::move(paths));
  return changed;
}

bool ApplyProjectDelta(Json& target, const Json& delta) {
  if (!target.isObject() || !delta.isObject()) return false;
  bool touched = false;
  ApplyEntityArray(target, "nodes", delta["upsertNodes"], delta["deleteNodeIds"], touched);
  ApplyEntityArray(target, "edges", delta["upsertEdges"], delta["deleteEdgeIds"], touched);
  ApplyEntityArray(target, "scripts", delta["upsertScripts"], delta["deleteScriptIds"], touched);
  const Json* patch = delta.find("patchSections");
  if (patch && patch->isObject()) {
    for (const auto& kv : patch->members()) {
      target.set(kv.first, kv.second);
      touched = true;
    }
  }
  if (const Json* paths = delta.find("patchPaths"); paths && paths->isArray())
    for (const Json& c : paths->items())
      if (ApplyPathChange(target, c)) touched = true;
  return touched;
}

CloudStatusInfo CollabFetchStatus(const std::wstring& baseUrl, const std::string& token) {
  CloudStatusInfo out;
  if (token.empty()) return out;
  std::string resp;
  if (!HttpJsonRequest(L"GET", baseUrl + L"/api/collab/status", "", token, out.httpStatus, resp, out.error)) {
    return out;
  }
  if (out.httpStatus < 200 || out.httpStatus >= 300) {
    out.error = ExtractErr(resp, out.httpStatus);
    return out;
  }
  Json j;
  if (!Json::Parse(resp, j) || !j.isObject()) {
    out.error = tx("서버 응답 형식이 올바르지 않습니다.");
    return out;
  }
  const Json& ent = j["entitlement"];
  out.cloudAddon = ent["cloudAddon"].str("none");
  out.canHostCloud = ent["canHostCloud"].asBool(false);
  out.maxMembers = static_cast<int>(ent["maxMembers"].asNumber(0));
  out.maxStorageBytes = static_cast<int64_t>(ent["maxStorageBytes"].asNumber(0));
  out.usedStorageBytes = static_cast<int64_t>(ent["usedStorageBytes"].asNumber(0));
  out.unreadNotifications = static_cast<int>(j["unreadNotifications"].asNumber(0));
  for (const Json& p : j["projects"].items()) {
    CloudProjectInfo cp;
    cp.id = p["id"].str();
    cp.name = p["name"].str();
    cp.role = p["role"].str("editor");
    cp.ownerUsername = p["ownerUsername"].str();
    cp.ownerNickname = p["ownerNickname"].str();
    cp.revision = static_cast<int64_t>(p["revision"].asNumber(1));
    cp.storageBytes = static_cast<int64_t>(p["storageBytes"].asNumber(0));
    cp.memberCount = static_cast<int>(p["memberCount"].asNumber(1));
    cp.onlineCount = static_cast<int>(p["onlineCount"].asNumber(0));
    cp.updatedAt = p["updatedAt"].str();
    out.projects.push_back(std::move(cp));
  }
  out.ok = true;
  return out;
}

CollabSimpleResult CollabCreateCloudProject(const std::wstring& baseUrl, const std::string& token,
                                            const std::string& desiredId, const std::string& name, const Json& projectJson) {
  CollabSimpleResult r;
  Json body = Json::Object();
  if (!desiredId.empty()) body.set("id", Json::String(desiredId));
  body.set("name", Json::String(name));
  body.set("projectJson", projectJson);
  std::string resp;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/collab/projects", body.Dump(-1), token, r.httpStatus, resp, r.message)) {
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    Json j;
    if (Json::Parse(resp, j) && j["project"].isObject()) {
      r.ok = true;
      r.stringValue = j["project"]["id"].str();
      r.numValue = static_cast<int64_t>(j["project"]["revision"].asNumber(1));
      r.message = tx("클라우드 프로젝트가 생성되었습니다.");
    }
  } else {
    r.message = ExtractErr(resp, r.httpStatus);
  }
  return r;
}

CloudProjectDetail CollabFetchProject(const std::wstring& baseUrl, const std::string& token, const std::string& projectId) {
  CloudProjectDetail out;
  std::string resp;
  if (!HttpJsonRequest(L"GET", baseUrl + L"/api/collab/projects/" + Widen(UrlEncode(projectId)), "", token, out.httpStatus, resp, out.error)) {
    return out;
  }
  if (out.httpStatus < 200 || out.httpStatus >= 300) {
    out.error = ExtractErr(resp, out.httpStatus);
    return out;
  }
  Json j;
  if (!Json::Parse(resp, j) || !j.isObject()) {
    out.error = tx("서버 응답 형식이 올바르지 않습니다.");
    return out;
  }
  const Json& p = j["project"];
  out.project.id = p["id"].str();
  out.project.name = p["name"].str();
  out.project.role = p["role"].str("editor");
  out.project.ownerUsername = p["ownerUsername"].str();
  out.project.ownerNickname = p["ownerNickname"].str();
  out.project.maxMembers = static_cast<int>(p["maxMembers"].asNumber(2));
  out.project.revision = static_cast<int64_t>(p["revision"].asNumber(1));
  out.project.storageBytes = static_cast<int64_t>(p["storageBytes"].asNumber(0));
  out.project.updatedAt = p["updatedAt"].str();
  for (const Json& m : j["members"].items()) {
    CloudMemberInfo cm;
    cm.userId = static_cast<int64_t>(m["userId"].asNumber(0));
    cm.username = m["username"].str();
    cm.nickname = m["nickname"].str();
    cm.role = m["role"].str("editor");
    cm.online = m["online"].asBool(false);
    out.members.push_back(std::move(cm));
  }
  for (const Json& inv : j["pendingInvitations"].items()) {
    CloudInvitationInfo ci;
    ci.id = static_cast<int64_t>(inv["id"].asNumber(0));
    ci.inviteeUsername = inv["inviteeUsername"].str();
    ci.inviteeNickname = inv["inviteeNickname"].str();
    ci.status = inv["status"].str();
    ci.createdAt = inv["createdAt"].str();
    out.pendingInvitations.push_back(std::move(ci));
  }
  for (const Json& a : j["assets"].items()) {
    CloudAssetInfo ca;
    ca.relPath = a["relPath"].str();
    ca.sha256 = a["sha256"].str();
    ca.sizeBytes = static_cast<int64_t>(a["sizeBytes"].asNumber(0));
    out.assets.push_back(std::move(ca));
  }
  out.projectJson = j["projectJson"];
  out.ok = true;
  return out;
}

CollabSimpleResult CollabPushSnapshot(const std::wstring& baseUrl, const std::string& token,
                                      const std::string& projectId, const Json& projectJson, int64_t baseRevision) {
  CollabSimpleResult r;
  Json body = Json::Object();
  if (baseRevision > 0) body.set("baseRevision", Json::Number(static_cast<double>(baseRevision)));
  body.set("projectJson", projectJson);
  std::string resp;
  std::wstring url = baseUrl + L"/api/collab/projects/" + Widen(UrlEncode(projectId)) + L"/snapshot";
  if (!HttpJsonRequest(L"PUT", url, body.Dump(-1), token, r.httpStatus, resp, r.message)) {
    return r;
  }
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    Json j;
    if (Json::Parse(resp, j)) r.numValue = static_cast<int64_t>(j["revision"].asNumber(1));
    r.ok = true;
    r.message = tx("클라우드 동기화 완료");
  } else {
    r.message = ExtractErr(resp, r.httpStatus);
  }
  return r;
}

CollabSimpleResult CollabDeleteCloudProject(const std::wstring& baseUrl, const std::string& token, const std::string& projectId) {
  CollabSimpleResult r;
  std::string resp;
  std::wstring url = baseUrl + L"/api/collab/projects/" + Widen(UrlEncode(projectId));
  if (!HttpJsonRequest(L"DELETE", url, "", token, r.httpStatus, resp, r.message)) return r;
  r.ok = (r.httpStatus >= 200 && r.httpStatus < 300);
  if (!r.ok) r.message = ExtractErr(resp, r.httpStatus);
  return r;
}

CollabSimpleResult CollabUploadAsset(const std::wstring& baseUrl, const std::string& token,
                                     const std::string& projectId, const std::string& relPath, const std::wstring& localFilePath) {
  CollabSimpleResult r;
  std::string resp;
  std::wstring url = baseUrl + L"/api/collab/projects/" + Widen(UrlEncode(projectId)) + L"/assets?path=" + Widen(UrlEncode(relPath));
  if (!HttpBinaryUpload(L"PUT", url, localFilePath, token, r.httpStatus, resp, r.message)) return r;
  r.ok = (r.httpStatus >= 200 && r.httpStatus < 300);
  if (!r.ok) {
    r.message = ExtractErr(resp, r.httpStatus);
  } else {
    Json j;
    if (Json::Parse(resp, j) && j.isObject()) r.stringValue = j["sha256"].str();  // the hash the server stored
  }
  return r;
}

CollabSimpleResult CollabDownloadAsset(const std::wstring& baseUrl, const std::string& token,
                                       const std::string& projectId, const std::string& relPath, const std::wstring& destFilePath) {
  CollabSimpleResult r;
  std::wstring url = baseUrl + L"/api/collab/projects/" + Widen(UrlEncode(projectId)) + L"/assets?path=" + Widen(UrlEncode(relPath));
  r.ok = HttpBinaryDownload(url, destFilePath, token, r.httpStatus, r.message);
  return r;
}

CollabSimpleResult CollabInviteUser(const std::wstring& baseUrl, const std::string& token,
                                    const std::string& projectId, const std::string& username) {
  CollabSimpleResult r;
  Json body = Json::Object();
  body.set("username", Json::String(username));
  std::string resp;
  std::wstring url = baseUrl + L"/api/collab/projects/" + Widen(UrlEncode(projectId)) + L"/invitations";
  if (!HttpJsonRequest(L"POST", url, body.Dump(-1), token, r.httpStatus, resp, r.message)) return r;
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    r.ok = true;
    r.message = tx("'{0}'님에게 협업 초대를 보냈습니다. 상대방 앱 알림에서 수락할 수 있습니다.", {Widen(username)});
  } else {
    r.message = ExtractErr(resp, r.httpStatus);
  }
  return r;
}

CollabSimpleResult CollabRevokeInvitation(const std::wstring& baseUrl, const std::string& token,
                                          const std::string& projectId, int64_t invitationId) {
  CollabSimpleResult r;
  std::string resp;
  std::wstring url = baseUrl + L"/api/collab/projects/" + Widen(UrlEncode(projectId)) + L"/invitations/" + std::to_wstring(invitationId);
  if (!HttpJsonRequest(L"DELETE", url, "", token, r.httpStatus, resp, r.message)) return r;
  r.ok = (r.httpStatus >= 200 && r.httpStatus < 300);
  if (!r.ok) r.message = ExtractErr(resp, r.httpStatus);
  return r;
}

CollabSimpleResult CollabRemoveMember(const std::wstring& baseUrl, const std::string& token,
                                      const std::string& projectId, int64_t userId) {
  CollabSimpleResult r;
  std::string resp;
  std::wstring url = baseUrl + L"/api/collab/projects/" + Widen(UrlEncode(projectId)) + L"/members/" + std::to_wstring(userId);
  if (!HttpJsonRequest(L"DELETE", url, "", token, r.httpStatus, resp, r.message)) return r;
  r.ok = (r.httpStatus >= 200 && r.httpStatus < 300);
  if (!r.ok) r.message = ExtractErr(resp, r.httpStatus);
  return r;
}

CollabNotificationsResult CollabFetchNotifications(const std::wstring& baseUrl, const std::string& token) {
  CollabNotificationsResult out;
  if (token.empty()) return out;
  std::string resp;
  if (!HttpJsonRequest(L"GET", baseUrl + L"/api/collab/notifications", "", token, out.httpStatus, resp, out.error)) return out;
  if (out.httpStatus < 200 || out.httpStatus >= 300) {
    out.error = ExtractErr(resp, out.httpStatus);
    return out;
  }
  Json j;
  if (!Json::Parse(resp, j) || !j.isObject()) return out;
  out.unreadCount = static_cast<int>(j["unreadCount"].asNumber(0));
  for (const Json& n : j["notifications"].items()) {
    out.notifications.push_back(ParseNotif(n));
  }
  out.ok = true;
  return out;
}

CollabSimpleResult CollabMarkNotificationsRead(const std::wstring& baseUrl, const std::string& token, const std::vector<int64_t>& ids) {
  CollabSimpleResult r;
  Json body = Json::Object();
  if (!ids.empty()) {
    Json arr = Json::Array();
    for (int64_t id : ids) arr.push(Json::Number(static_cast<double>(id)));
    body.set("ids", std::move(arr));
  }
  std::string resp;
  if (!HttpJsonRequest(L"POST", baseUrl + L"/api/collab/notifications/read", body.Dump(-1), token, r.httpStatus, resp, r.message)) return r;
  r.ok = (r.httpStatus >= 200 && r.httpStatus < 300);
  if (!r.ok) r.message = ExtractErr(resp, r.httpStatus);
  return r;
}

CollabSimpleResult CollabRespondInvitation(const std::wstring& baseUrl, const std::string& token,
                                           int64_t invitationId, bool accept, std::string& outProjectName) {
  CollabSimpleResult r;
  std::string resp;
  std::wstring url = baseUrl + L"/api/collab/invitations/" + std::to_wstring(invitationId) + (accept ? L"/accept" : L"/decline");
  if (!HttpJsonRequest(L"POST", url, "{}", token, r.httpStatus, resp, r.message)) return r;
  if (r.httpStatus >= 200 && r.httpStatus < 300) {
    Json j;
    if (Json::Parse(resp, j) && j.isObject()) {
      r.stringValue = j["projectId"].str();
      outProjectName = j["projectName"].str();
    }
    r.ok = true;
    r.message = accept ? tx("협업 초대를 수락했습니다.") : tx("협업 초대를 거절했습니다.");
  } else {
    r.message = ExtractErr(resp, r.httpStatus);
  }
  return r;
}

// ---------------------------------------------------------------------------------------------------
// Cloud asset files

std::string NormalizeCloudAssetPath(std::string_view raw) {
  size_t b = 0, e = raw.size();
  while (b < e && static_cast<unsigned char>(raw[b]) <= ' ') ++b;
  while (e > b && static_cast<unsigned char>(raw[e - 1]) <= ' ') --e;
  std::string rel(raw.substr(b, e - b));
  std::replace(rel.begin(), rel.end(), '\\', '/');
  size_t lead = rel.find_first_not_of('/');
  rel.erase(0, lead == std::string::npos ? rel.size() : lead);
  if (rel.rfind("assets/", 0) != 0) return {};
  // ':' would name a drive or an NTFS stream here; '%' is kept out because storage keys are URL-decoded.
  if (rel.find_first_of(std::string_view(":%\0", 3)) != std::string::npos) return {};
  if (Widen(rel).size() > 260) return {};  // the server counts UTF-16 units
  size_t pos = 0;
  while (true) {
    size_t slash = rel.find('/', pos);
    std::string_view seg = std::string_view(rel).substr(pos, slash == std::string::npos ? std::string::npos : slash - pos);
    if (seg.empty() || seg == "." || seg == "..") return {};
    if (slash == std::string::npos) break;
    pos = slash + 1;
  }
  return rel;
}

std::wstring CloudAssetLocalPath(const std::wstring& projectDir, const std::string& rel) {
  std::wstring w = Widen(rel);
  std::replace(w.begin(), w.end(), L'/', L'\\');
  return projectDir + L"\\" + w;
}

namespace {
void CollectAssetStrings(const Json& j, std::unordered_set<std::string>& out) {
  switch (j.type()) {
    case Json::Type::String: {
      const std::string& s = j.asString();
      if (s.size() > 7 && s.find("assets") != std::string::npos) {
        std::string rel = NormalizeCloudAssetPath(s);
        if (!rel.empty()) out.insert(std::move(rel));
      }
      break;
    }
    case Json::Type::Array:
      for (const Json& v : j.items()) CollectAssetStrings(v, out);
      break;
    case Json::Type::Object:
      for (const auto& kv : j.members()) CollectAssetStrings(kv.second, out);
      break;
    default:
      break;
  }
}

bool ReadLocalAssetStamp(const std::wstring& path, LocalAssetStamp& out) {
  WIN32_FILE_ATTRIBUTE_DATA fa{};
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
  out.size = (static_cast<uint64_t>(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
  out.writeTime = static_cast<int64_t>((static_cast<uint64_t>(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime);
  out.sha256.clear();
  return true;
}

// Hash of the file at `path`, reusing the remembered one while size and write time are unchanged.
bool CurrentAssetState(const std::wstring& path, const LocalAssetStamp* known, LocalAssetStamp& out) {
  if (!ReadLocalAssetStamp(path, out)) return false;
  if (known && known->size == out.size && known->writeTime == out.writeTime && !known->sha256.empty()) out.sha256 = known->sha256;
  else out.sha256 = Sha256File(path);
  return !out.sha256.empty();
}

// Asset transfers come in bursts (a whole project on first upload or open); a 429 pauses and retries a
// bounded number of times instead of dropping the file.
template <class Fn>
CollabSimpleResult RetryWhenRateLimited(Fn&& fn) {
  static constexpr DWORD kPauseMs[] = {2000, 5000, 10000};
  CollabSimpleResult r = fn();
  for (DWORD pause : kPauseMs) {
    if (r.httpStatus != 429) break;
    Sleep(pause);
    r = fn();
  }
  return r;
}
}  // namespace

std::vector<std::string> CollectReferencedAssetPaths(const Json& json) {
  std::unordered_set<std::string> found;
  CollectAssetStrings(json, found);
  std::vector<std::string> out(found.begin(), found.end());
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<std::string> MissingLocalAssets(const std::wstring& projectDir, const std::vector<std::string>& rels) {
  std::vector<std::string> out;
  for (const std::string& rel : rels) {
    DWORD attr = GetFileAttributesW(CloudAssetLocalPath(projectDir, rel).c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) out.push_back(rel);
  }
  return out;
}

std::vector<std::string> ListLocalAssetFiles(const std::wstring& projectDir) {
  std::vector<std::string> out;
  std::error_code ec;
  std::filesystem::path root(projectDir);
  std::filesystem::path assetsDir = root / L"assets";
  if (!std::filesystem::is_directory(assetsDir, ec)) return out;
  for (auto it = std::filesystem::recursive_directory_iterator(assetsDir, std::filesystem::directory_options::skip_permission_denied, ec);
       !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
    std::error_code fileEc;
    if (!it->is_regular_file(fileEc)) continue;
    std::wstring ext = it->path().extension().wstring();
    if (_wcsicmp(ext.c_str(), L".tmp") == 0) continue;  // HttpBinaryDownload's partial file
    std::filesystem::path relPath = std::filesystem::relative(it->path(), root, fileEc);
    if (fileEc) continue;
    std::string rel = NormalizeCloudAssetPath(Narrow(relPath.wstring()));
    if (!rel.empty()) out.push_back(std::move(rel));
  }
  std::sort(out.begin(), out.end());
  return out;
}

bool ShouldUploadAsset(const std::string* serverSha, const LocalAssetStamp* lastSynced, const std::string& localSha) {
  if (localSha.empty()) return false;
  if (lastSynced && lastSynced->rejected && lastSynced->sha256 == localSha) return false;
  if (!serverSha) return true;
  if (*serverSha == localSha) return false;
  return lastSynced && !lastSynced->sha256.empty() && lastSynced->sha256 != localSha;
}

CloudAssetSyncResult RunCloudAssetSync(CloudAssetSyncJob job) {
  CloudAssetSyncResult res;
  // Working copies of the caller's state; res carries back only what this job learned.
  AssetShaMap& shas = job.serverShas;
  LocalAssetStamps& stamps = job.stamps;
  auto learnSha = [&](const std::string& rel, const std::string& sha) {
    shas[rel] = sha;
    res.serverShas[rel] = sha;
  };
  auto learnStamp = [&](const std::string& rel, const LocalAssetStamp& st) {
    stamps[rel] = st;
    res.stamps[rel] = st;
  };

  std::vector<std::string> fetch;
  for (const std::string& raw : job.downloads) {
    std::string rel = NormalizeCloudAssetPath(raw);
    if (!rel.empty()) fetch.push_back(std::move(rel));
  }
  if (job.refreshIndex) {
    CloudProjectDetail det = CollabFetchProject(job.baseUrl, job.token, job.projectId);
    if (det.ok) {
      shas.clear();
      for (const CloudAssetInfo& a : det.assets) {
        std::string rel = NormalizeCloudAssetPath(a.relPath);
        if (rel.empty() || a.sha256.empty()) continue;
        shas[rel] = a.sha256;
        fetch.push_back(rel);  // only downloaded below when the local copy differs
      }
      res.refreshed = true;
    }
  }
  std::sort(fetch.begin(), fetch.end());
  fetch.erase(std::unique(fetch.begin(), fetch.end()), fetch.end());

  // 1. Bring local files in line with the server (its copy wins for files that differ).
  for (const std::string& rel : fetch) {
    std::wstring dest = CloudAssetLocalPath(job.projectDir, rel);
    auto known = shas.find(rel);
    auto stampIt = stamps.find(rel);
    const LocalAssetStamp* last = stampIt == stamps.end() ? nullptr : &stampIt->second;
    LocalAssetStamp now;
    if (CurrentAssetState(dest, last, now)) {
      if (known != shas.end() && known->second == now.sha256) {
        learnStamp(rel, now);
        continue;
      }
      // No server hash to compare with: keep the local file rather than guess which copy is newer.
      if (known == shas.end()) continue;
      // Edited here while the server still has what was last synced: the upload scan below sends it.
      if (last && !last->rejected && last->sha256 == known->second) continue;
    }
    CollabSimpleResult dl = RetryWhenRateLimited([&] { return CollabDownloadAsset(job.baseUrl, job.token, job.projectId, rel, dest); });
    if (!dl.ok) {
      res.unavailable.push_back(rel);  // not uploaded yet: its asset_updated announcement triggers the next try
      continue;
    }
    LocalAssetStamp got;
    if (CurrentAssetState(dest, nullptr, got)) {
      learnStamp(rel, got);
      learnSha(rel, got.sha256);  // what the server holds now, even if it changed since the list was read
    }
    res.downloaded.push_back(rel);
  }

  // 2. Upload what the server lacks or what changed here. Needs the server's list to compare against.
  if (job.scanUploads && (job.indexReady || res.refreshed)) {
    for (const std::string& rel : ListLocalAssetFiles(job.projectDir)) {
      std::wstring path = CloudAssetLocalPath(job.projectDir, rel);
      auto stampIt = stamps.find(rel);
      const LocalAssetStamp* last = stampIt == stamps.end() ? nullptr : &stampIt->second;
      LocalAssetStamp now;
      if (!CurrentAssetState(path, last, now)) continue;
      auto server = shas.find(rel);
      const std::string* serverSha = server == shas.end() ? nullptr : &server->second;
      if (serverSha && *serverSha == now.sha256) {
        if (!last || last->sha256 != now.sha256 || last->writeTime != now.writeTime || last->size != now.size) learnStamp(rel, now);
        continue;
      }
      if (!ShouldUploadAsset(serverSha, last, now.sha256)) continue;
      CollabSimpleResult up = RetryWhenRateLimited([&] { return CollabUploadAsset(job.baseUrl, job.token, job.projectId, rel, path); });
      if (up.ok) {
        learnSha(rel, up.stringValue.empty() ? now.sha256 : up.stringValue);
        learnStamp(rel, now);
        res.uploaded.push_back(rel);
      } else {
        res.failedUploads.push_back(rel);
        if (res.uploadError.empty()) res.uploadError = up.message;
        // Refused outright (quota, invalid path): remember the content so later saves do not resend it.
        if (up.httpStatus >= 400 && up.httpStatus < 500) {
          now.rejected = true;
          learnStamp(rel, now);
        }
      }
    }
  }
  if (res.refreshed) res.serverShas = std::move(shas);
  return res;
}

// ---------------------------------------------------------------------------------------------------
// Pure WinHTTP WebSocket client

CollabWsClient::~CollabWsClient() { stop(); }

void CollabWsClient::start(HWND notifyHwnd, const std::wstring& baseUrl, const std::string& token) {
  stop();
  if (token.empty() || baseUrl.empty()) return;
  notifyHwnd_ = notifyHwnd;
  baseUrl_ = baseUrl;
  token_ = token;
  running_ = true;
  worker_ = std::thread(&CollabWsClient::runLoop, this);
}

void CollabWsClient::stop() {
  running_ = false;
  connected_ = false;
  supportsPaths_ = false;
  supportsSignals_ = false;
  HINTERNET wsToClose = nullptr;
  {
    std::lock_guard<std::mutex> lk(mu_);
    outQueue_.clear();
    desiredRoom_.clear();
    wsToClose = static_cast<HINTERNET>(activeWs_);
    activeWs_ = nullptr;
  }
  cv_.notify_all();
  if (wsToClose) {
    WinHttpWebSocketClose(wsToClose, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
    WinHttpCloseHandle(wsToClose);
  }
  if (worker_.joinable()) worker_.join();
  if (writer_.joinable()) writer_.join();
}

std::string CollabWsClient::currentRoom() const {
  std::lock_guard<std::mutex> lk(mu_);
  return desiredRoom_;
}

void CollabWsClient::sendTextRaw(const std::string& text) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (!running_) return;
    if (outQueue_.size() > 200) outQueue_.pop_front();
    outQueue_.push_back(text);
  }
  cv_.notify_one();
}

void CollabWsClient::joinRoom(const std::string& projectId) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    desiredRoom_ = projectId;
  }
  if (!projectId.empty() && connected_.load()) {
    Json j = Json::Object();
    j.set("type", Json::String("join"));
    j.set("projectId", Json::String(projectId));
    sendTextRaw(j.Dump(-1));
  }
}

void CollabWsClient::leaveRoom() {
  std::string prev;
  {
    std::lock_guard<std::mutex> lk(mu_);
    prev = desiredRoom_;
    desiredRoom_.clear();
  }
  if (!prev.empty() && connected_.load()) {
    Json j = Json::Object();
    j.set("type", Json::String("leave"));
    sendTextRaw(j.Dump(-1));
  }
}

void CollabWsClient::sendPresence(const Json& presencePayload) {
  std::string room = currentRoom();
  if (room.empty() || !connected_.load()) return;
  Json msg = presencePayload;
  msg.set("type", Json::String("presence"));
  msg.set("projectId", Json::String(room));
  sendTextRaw(msg.Dump(-1));
}

void CollabWsClient::sendOp(const std::string& projectId, const std::string& opId, const Json& changes) {
  if (projectId.empty() || !connected_.load()) return;
  Json msg = Json::Object();
  msg.set("type", Json::String("op"));
  msg.set("projectId", Json::String(projectId));
  msg.set("opId", Json::String(opId));
  msg.set("changes", changes);
  sendTextRaw(msg.Dump(-1));
}

void CollabWsClient::sendSignal(const std::string& kind, int64_t toUserId, const Json& payload) {
  std::string room = currentRoom();
  if (room.empty() || !connected_.load()) return;
  Json msg = Json::Object();
  msg.set("type", Json::String("signal"));
  msg.set("projectId", Json::String(room));
  msg.set("kind", Json::String(kind));
  if (toUserId > 0) msg.set("toUserId", Json::Number(static_cast<double>(toUserId)));
  msg.set("payload", payload.isObject() ? payload : Json::Object());
  sendTextRaw(msg.Dump(-1));
}

void CollabWsClient::pushEvent(CollabWsEvent ev) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    inEvents_.push_back(std::move(ev));
  }
  if (notifyHwnd_) PostMessageW(notifyHwnd_, kCollabEventMessage, 0, 0);
}

void CollabWsClient::popEvents(std::vector<CollabWsEvent>& out) {
  std::lock_guard<std::mutex> lk(mu_);
  out.swap(inEvents_);
  inEvents_.clear();
}

void CollabWsClient::handleServerMessage(const std::string& utf8) {
  Json j;
  if (!Json::Parse(utf8, j) || !j.isObject()) return;
  std::string type = j["type"].str();
  CollabWsEvent ev;
  ev.projectId = j["projectId"].str();
  ev.revision = static_cast<int64_t>(j["revision"].asNumber(0));
  if (type == "notification") {
    ev.type = CollabWsEvent::Type::Notification;
    ev.notification = ParseNotif(j["notification"]);
  } else if (type == "room_state") {
    ev.type = CollabWsEvent::Type::RoomState;
    for (const Json& p : j["peers"].items()) ev.peers.push_back(ParsePeer(p));
    bool paths = false, signals = false;
    for (const Json& f : j["features"].items()) {
      if (f.str() == "patchPaths") paths = true;
      if (f.str() == "signal") signals = true;
    }
    supportsPaths_ = paths;
    supportsSignals_ = signals;
  } else if (type == "peer_joined") {
    ev.type = CollabWsEvent::Type::PeerJoined;
    ev.peer = ParsePeer(j["peer"]);
  } else if (type == "peer_left") {
    ev.type = CollabWsEvent::Type::PeerLeft;
    ev.peer.userId = static_cast<int64_t>(j["userId"].asNumber(0));
    ev.peer.username = j["username"].str();
  } else if (type == "presence") {
    ev.type = CollabWsEvent::Type::Presence;
    ev.peer = ParsePeer(j["peer"]);
  } else if (type == "op_ack") {
    ev.type = CollabWsEvent::Type::OpAck;
  } else if (type == "op_applied") {
    ev.type = CollabWsEvent::Type::OpApplied;
    ev.senderUserId = static_cast<int64_t>(j["senderUserId"].asNumber(0));
    ev.senderUsername = j["senderUsername"].str();
    ev.changes = j["changes"];
  } else if (type == "doc_sync") {
    ev.type = CollabWsEvent::Type::DocSync;
    ev.projectJson = j["projectJson"];
  } else if (type == "asset_updated") {
    ev.type = CollabWsEvent::Type::AssetUpdated;
    ev.relPath = j["relPath"].str();
    ev.sha256 = j["sha256"].str();
    ev.senderUserId = static_cast<int64_t>(j["senderUserId"].asNumber(0));
  } else if (type == "signal") {
    ev.type = CollabWsEvent::Type::Signal;
    ev.signalKind = j["kind"].str();
    ev.senderUserId = static_cast<int64_t>(j["fromUserId"].asNumber(0));
    ev.senderUsername = j["fromUsername"].str();
    std::string nick = j["fromNickname"].str();
    ev.senderName = nick.empty() ? ev.senderUsername : nick;
    ev.senderColor = j["fromColor"].str("#4EA8DE");
    ev.payload = j["payload"];
  } else if (type == "kicked") {
    ev.type = CollabWsEvent::Type::Kicked;
    ev.reason = j["reason"].str();
  } else if (type == "error") {
    ev.type = CollabWsEvent::Type::Error;
    ev.errorText = Widen(j["error"].str());
  } else {
    return;
  }
  pushEvent(std::move(ev));
}

void CollabWsClient::runLoop() {
  int backoffMs = 1000;
  while (running_.load()) {
    URL_COMPONENTS uc{sizeof uc};
    wchar_t host[256] = {}, path[4096] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    std::wstring httpUrl = baseUrl_ + L"/ws/collab";
    if (!WinHttpCrackUrl(httpUrl.c_str(), 0, 0, &uc)) break;

    HINTERNET session = WinHttpOpen(L"RenNodeStudio", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) session = WinHttpOpen(L"RenNodeStudio", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET conn = session ? WinHttpConnect(session, host, uc.nPort, 0) : nullptr;
    HINTERNET req = conn ? WinHttpOpenRequest(conn, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                              uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                         : nullptr;

    HINTERNET ws = nullptr;
    if (req) {
      BOOL upOpt = WinHttpSetOption(req, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0);
      std::wstring wtok(token_.begin(), token_.end());
      std::wstring hdr = L"X-RenNode-Client: desktop\r\nAuthorization: Bearer " + wtok + L"\r\n";
      if (upOpt &&
          WinHttpSendRequest(req, hdr.c_str(), static_cast<DWORD>(hdr.size()), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
          WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0, sz = sizeof status;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (status == 101) {
          ws = WinHttpWebSocketCompleteUpgrade(req, 0);
        }
      }
      WinHttpCloseHandle(req);
      req = nullptr;
    }

    if (!ws) {
      if (conn) WinHttpCloseHandle(conn);
      if (session) WinHttpCloseHandle(session);
      if (!running_.load()) break;
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait_for(lk, std::chrono::milliseconds(backoffMs), [&] { return !running_.load(); });
      backoffMs = std::min(backoffMs * 2, 15000);
      continue;
    }

    backoffMs = 1000;
    {
      std::lock_guard<std::mutex> lk(mu_);
      activeWs_ = ws;
      outQueue_.clear();
      if (!desiredRoom_.empty()) {
        Json j = Json::Object();
        j.set("type", Json::String("join"));
        j.set("projectId", Json::String(desiredRoom_));
        outQueue_.push_back(j.Dump(-1));
      }
    }
    connected_ = true;
    pushEvent(CollabWsEvent{CollabWsEvent::Type::Connected});

    // Dedicated writer + 25s ping loop while this socket stays open
    std::atomic<bool> sockAlive{true};
    if (writer_.joinable()) writer_.join();
    writer_ = std::thread([&] {
      while (running_.load() && sockAlive.load()) {
        std::string payload;
        {
          std::unique_lock<std::mutex> lk(mu_);
          cv_.wait_for(lk, std::chrono::seconds(25), [&] {
            return !running_.load() || !sockAlive.load() || !outQueue_.empty();
          });
          if (!running_.load() || !sockAlive.load()) break;
          if (!outQueue_.empty()) {
            payload = std::move(outQueue_.front());
            outQueue_.pop_front();
          } else {
            payload = "{\"type\":\"ping\"}";
          }
        }
        DWORD sendErr = WinHttpWebSocketSend(
            ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
            const_cast<char*>(payload.data()), static_cast<DWORD>(payload.size()));
        if (sendErr != NO_ERROR) {
          sockAlive = false;
          break;
        }
      }
    });

    // Blocking receive loop
    std::string msgBuf;
    std::vector<char> chunk(32768);
    while (running_.load() && sockAlive.load()) {
      DWORD bytesRead = 0;
      WINHTTP_WEB_SOCKET_BUFFER_TYPE bufType = WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE;
      DWORD err = WinHttpWebSocketReceive(ws, chunk.data(), static_cast<DWORD>(chunk.size()), &bytesRead, &bufType);
      if (err != NO_ERROR) break;
      if (bufType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break;
      if (bufType == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE || bufType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
        msgBuf.append(chunk.data(), bytesRead);
        if (msgBuf.size() > 24 * 1024 * 1024) {
          msgBuf.clear();
          break;
        }
        if (bufType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
          std::string full = std::move(msgBuf);
          msgBuf.clear();
          handleServerMessage(full);
        }
      }
    }

    sockAlive = false;
    connected_ = false;
    supportsPaths_ = false;
    supportsSignals_ = false;
    cv_.notify_all();
    if (writer_.joinable()) writer_.join();

    {
      std::lock_guard<std::mutex> lk(mu_);
      if (activeWs_ == ws) activeWs_ = nullptr;
    }
    WinHttpCloseHandle(ws);
    if (conn) WinHttpCloseHandle(conn);
    if (session) WinHttpCloseHandle(session);
    pushEvent(CollabWsEvent{CollabWsEvent::Type::Disconnected});

    if (running_.load()) {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait_for(lk, std::chrono::milliseconds(backoffMs), [&] { return !running_.load(); });
    }
  }
}
