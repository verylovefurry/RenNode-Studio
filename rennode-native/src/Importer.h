#pragma once
#include <string>
#include <vector>

#include "Json.h"

// Bringing Ren'Py sources in (rennode-studio/core/renpyImporter.ts, tutorialArrangement.ts,
// studioTutorial.ts). Copyright protection: only plain, unbuilt .rpy sources may be imported.

struct ImportReport {
  Json project;
  std::vector<std::string> warnings;  // UTF-8, already prefixed with the file name
  size_t chapterCount = 0, codeNodeCount = 0;
};

// Each returns false with a user-facing `error` (the import is refused or impossible).
bool AssertImportableScript(const std::wstring& fileLabel, const std::string& content, std::wstring& error);
bool AssertImportableFolder(const std::wstring& root, std::wstring& error);

// A whole Ren'Py project folder (or its game folder) as a new project. Non-chapter files are copied to
// <projectDir>\game. `now` stamps updatedAt.
bool ImportRenpyProjectFolder(const std::wstring& sourceDir, const std::string& projectId, const std::wstring& projectDir, const std::string& name,
                              const std::string& sdkPath, const std::string& now, ImportReport& out, std::wstring& error);

// Adds .rpy files to a project as new chapters. `stamp` is Date.now().toString(36) of the import.
bool ImportScriptFilesIntoProject(const Json& project, const std::vector<std::wstring>& sourcePaths, const std::string& stamp, ImportReport& out,
                                  std::wstring& error);

// True for Ren'Py's own tutorial game (its lessons are then chained in order).
bool IsRenpyTutorialFolder(const std::wstring& sourceDir, std::wstring& gameDir);
Json ArrangeTutorialProject(const Json& project, const std::wstring& tutorialGameDir, int* linked = nullptr);

// The RenNode Studio tutorial project (node examples), drawn with the SDK tutorial's art and music.
void CopyTutorialAssets(const std::wstring& sdkPath, const std::wstring& projectDir);
Json CreateStudioTutorialProject(const std::string& id, const std::string& name, const std::string& sdkPath, const std::string& now);

// shared/projectDefaults.ts validateScriptFileName: "" when the name is usable.
std::string ValidateScriptFileName(const std::string& fileName, const Json& otherScripts, const Json& rawFiles, bool* nameTaken = nullptr);
