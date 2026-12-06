#pragma once
#include <windows.h>

#include <string>
#include <vector>

#include "Json.h"

// Asset files of a project (rennode-studio/core/studioService.ts importAsset / renameAsset /
// projectFolder) and the project-wide path bookkeeping that goes with them.

// File-name stem kept recognisable: letters and digits of any language stay; spaces, dots and characters
// unsafe in file names or Ren'Py strings become "_" (at most 60 UTF-16 units).
std::wstring SafeFileStem(const std::wstring& raw);

// Copies `source` into <project>/assets/<kind>/<stem>_<base36 time><ext>; relOut is "assets/<kind>/<name>".
bool ImportAssetFile(const std::wstring& projectDir, const std::string& kind, const std::wstring& source, std::string& relOut, std::wstring& error);

// Renames an asset file in its folder (extension kept); a taken name gets "_2", "_3", ….
bool RenameAssetFile(const std::wstring& projectDir, const std::string& rel, const std::wstring& newName, std::string& relOut, std::wstring& error);

// <project>/assets/<kind> (created when missing), or the project folder itself when kind is empty.
std::wstring AssetFolder(const std::wstring& projectDir, const std::string& kind);
void OpenInExplorer(const std::wstring& folder);

// Native open-file dialog; empty when cancelled.
std::vector<std::wstring> PickFiles(HWND owner, const std::wstring& title, const std::wstring& filterName, const std::wstring& patterns, bool multiple);
// Native save dialog with one file type ("*.zip"); empty when cancelled.
std::wstring PickSaveFile(HWND owner, const std::wstring& title, const std::wstring& defaultName, const std::wstring& filterName, const std::wstring& pattern);
// Native folder dialog; empty when cancelled.
std::wstring PickFolder(HWND owner, const std::wstring& title);
// Colour dialog seeded with "#rrggbb"; false when cancelled.
bool PickColor(HWND owner, const std::string& current, std::string& out);

bool HasNonEnglishName(const std::string& rel);  // any non-ASCII character in the file name
std::wstring FileStemOf(const std::string& rel);
std::wstring FileExtOf(const std::string& rel);
std::wstring BaseNameNoExt(const std::wstring& path);

// Every string value equal to `from` becomes `to` (object keys untouched).
void ReplaceStringDeep(Json& j, const std::string& from, const std::string& to);
// Drops extracted animation frames whose source image is no longer referenced anywhere in the project.
void PruneAnimations(Json& project);
