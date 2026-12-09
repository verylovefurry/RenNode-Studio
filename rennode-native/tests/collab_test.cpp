#include <cstdio>
#include <filesystem>
#include <string>

#include "../src/Account.h"
#include "../src/App.h"
#include "../src/CollabClient.h"
#include "../src/Json.h"

namespace fs = std::filesystem;

namespace {
int g_fail = 0;
void Check(bool ok, const char* msg) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

Json MakeNode(const std::string& id, const std::string& text, double x) {
  Json n = Json::Object();
  n.set("id", Json::String(id));
  n.set("type", Json::String("dialogue"));
  n.set("scriptId", Json::String("s_main"));
  Json pos = Json::Object();
  pos.set("x", Json::Number(x));
  pos.set("y", Json::Number(100));
  n.set("position", std::move(pos));
  Json data = Json::Object();
  data.set("text", Json::String(text));
  n.set("data", std::move(data));
  return n;
}
}  // namespace

int main() {
  // 1. Entitlement checks: Free host cannot host, Cloud Basic=2, Cloud Team=5, Admin=5
  {
    AccountState a;
    a.loggedIn = true;
    a.planCode = "free";
    a.cloudAddon = "none";
    Check(!a.canHostCloud() && a.maxCloudMembers() == 0, "Free user cannot host cloud project");

    a.cloudAddon = "cloud_basic";
    Check(a.canHostCloud() && a.maxCloudMembers() == 2, "Cloud Basic allows max 2 members");

    a.cloudAddon = "cloud_team";
    Check(a.canHostCloud() && a.maxCloudMembers() == 5, "Cloud Team allows max 5 members");

    a.cloudAddon = "none";
    a.role = "admin";
    Check(a.canHostCloud() && a.maxCloudMembers() == 5, "Admin role can host cloud project");
  }

  // 2. Concurrent conflict-free entity merge (ComputeProjectDelta + ApplyProjectDelta)
  {
    Json base = Json::Object();
    base.set("id", Json::String("proj_1"));
    base.set("name", Json::String("Original"));
    Json bNodes = Json::Array();
    bNodes.push(MakeNode("n1", "Hello", 100));
    bNodes.push(MakeNode("n2", "World", 300));
    base.set("nodes", bNodes);
    base.set("edges", Json::Array());
    Json bScripts = Json::Array();
    Json sc = Json::Object();
    sc.set("id", Json::String("s_main"));
    sc.set("title", Json::String("Main"));
    bScripts.push(sc);
    base.set("scripts", bScripts);

    // Identical snapshots yield empty delta
    Json emptyDelta;
    Check(!ComputeProjectDelta(base, base, emptyDelta), "No delta on identical snapshot");

    // User A modifies n1 and deletes n2, while User B concurrently adds n3
    Json userA = base;
    userA.find("nodes")->items()[0].find("data")->set("text", Json::String("Edited A"));
    userA.find("nodes")->items().pop_back();  // remove n2
    userA.set("name", Json::String("Renamed by A"));

    Json deltaA;
    Check(ComputeProjectDelta(base, userA, deltaA), "ComputeProjectDelta detects changes");

    Json userB = base;
    userB.find("nodes")->push(MakeNode("n3", "Added B", 500));

    Check(ApplyProjectDelta(userB, deltaA), "ApplyProjectDelta applies A's changes onto B");
    Check(userB["name"].str() == "Renamed by A", "Section patch merged cleanly");
    const auto& finalNodes = userB["nodes"].items();
    Check(finalNodes.size() == 2, "Deleted n2 removed while concurrent n3 preserved");
    Check(finalNodes[0]["id"].str() == "n1" && finalNodes[0]["data"]["text"].str() == "Edited A", "Node n1 updated");
    Check(finalNodes[1]["id"].str() == "n3", "Concurrent node n3 preserved");
  }

  // 3. Per-project CloudLinkInfo persistence roundtrip (studio-config.json)
  {
    fs::path tmpDir = fs::temp_directory_path() / L"rennode_collab_unit_test";
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
    fs::create_directories(tmpDir, ec);

    AppPaths paths;
    paths.configDir = tmpDir.wstring();

    CloudLinkInfo info;
    info.cloudProjectId = "cloud_abc123";
    info.role = "editor";
    info.localSaveEnabled = false;
    info.lastRevision = 17;

    Check(SaveCloudLink(paths, "proj_local_1", info), "SaveCloudLink succeeds");
    Check(FindLocalProjectByCloudId(paths, "cloud_abc123") == "proj_local_1", "FindLocalProjectByCloudId matches");

    CloudLinkInfo loaded;
    Check(LoadCloudLink(paths, "proj_local_1", loaded), "LoadCloudLink succeeds");
    Check(loaded.cloudProjectId == "cloud_abc123" && loaded.role == "editor" && !loaded.localSaveEnabled &&
              loaded.lastRevision == 17,
          "CloudLinkInfo fields preserved accurately");

    Check(RemoveCloudLink(paths, "proj_local_1"), "RemoveCloudLink succeeds");
    Check(!LoadCloudLink(paths, "proj_local_1", loaded), "Removed link no longer loads");

    fs::remove_all(tmpDir, ec);
  }

  if (g_fail == 0) {
    std::printf("PASS Collab: entitlements, entity-level conflict-free merge, and CloudLink persistence ok\n");
    return 0;
  }
  return 1;
}
