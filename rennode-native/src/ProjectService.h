#pragma once
#include <string>
#include <vector>

#include "App.h"
#include "Importer.h"

// Making projects on disk (core/studioService.ts createProject, importRenpyProject, importScriptFiles).
// Each returns false with a user-facing `error`; a half-made project folder is removed again.

// proj_<Date.now() in base 36>
std::string NewProjectId();

// Studio-made projects use Ren'Py's tutorial GUI images under assets/gui (copied once from the SDK).
void EnsureGuiAssets(const AppPaths& paths, const std::wstring& projectDir);

// A blank project (official GUI only) or the RenNode Studio tutorial (needs the SDK for its art).
bool CreateProject(const AppPaths& paths, const std::wstring& name, bool tutorial, ImportReport& out, std::wstring& error);

// A Ren'Py project folder (or its game folder) as a new project; Ren'Py's own tutorial is chained in order.
bool ImportProjectFolder(const AppPaths& paths, const std::wstring& sourceDir, const std::wstring& name, ImportReport& out, std::wstring& error);

// .rpy files added to the open project as chapters; the result is saved to `projectDir`.
bool ImportScriptFiles(const Json& project, const std::wstring& projectDir, const std::vector<std::wstring>& files, ImportReport& out, std::wstring& error);

// Permanently removes a project folder under paths.projectsRoot.
bool DeleteProject(const AppPaths& paths, const std::wstring& projectId, std::wstring& error);

// The chapter a project opens on: the one holding the game's start label, else the first.
std::string PickActiveScript(const Json& project);
