@echo off
rem Builds and runs the native tests. Usage: test.bat [projectsRoot]
rem   1. JSON round trip on real project.json files and JS number formatting
rem   2. Ren'Py compiler output vs the TypeScript compiler (tests/golden/out, made by tests/golden/gen.mts)
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find VC\Auxiliary\Build\vcvars64.bat`) do set "VCVARS=%%i"
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VCVARS%" >nul || exit /b 1
if not exist build\tests mkdir build\tests
set "CL_OPTS=/nologo /std:c++20 /utf-8 /EHsc /W4 /O2 /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Fobuild\tests\ /Fdbuild\tests\"

cl %CL_OPTS% /Febuild\tests\json_roundtrip.exe tests\json_roundtrip.cpp src\Json.cpp src\Utf.cpp || exit /b 1
cl %CL_OPTS% /Febuild\tests\compile_golden.exe tests\compile_golden.cpp src\ProjectDefaults.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\Js.cpp src\Json.cpp src\Utf.cpp src\App.cpp shell32.lib ole32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\parse_golden.exe tests\parse_golden.cpp src\RenpyParser.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\Js.cpp src\Json.cpp src\Utf.cpp src\App.cpp shell32.lib ole32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\asset_files.exe tests\asset_files.cpp src\AssetFiles.cpp src\App.cpp src\Project.cpp src\ProjectDefaults.cpp src\Js.cpp src\Json.cpp src\Utf.cpp shell32.lib ole32.lib comdlg32.lib user32.lib advapi32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\zip_test.exe tests\zip_test.cpp src\Zip.cpp src\Exporter.cpp src\SystemMessages.cpp src\Watermark.cpp src\Sdk.cpp src\App.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\ProjectDefaults.cpp src\Js.cpp src\Json.cpp src\Utf.cpp shell32.lib ole32.lib user32.lib advapi32.lib bcrypt.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\import_golden.exe tests\import_golden.cpp src\Importer.cpp src\RenpyParser.cpp src\Exporter.cpp src\SystemMessages.cpp src\Watermark.cpp src\Zip.cpp src\Sdk.cpp src\App.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\ProjectDefaults.cpp src\Js.cpp src\Json.cpp src\Utf.cpp shell32.lib ole32.lib user32.lib advapi32.lib bcrypt.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\gui_zip_test.exe tests\gui_zip_test.cpp src\GuiPresetZip.cpp src\AnimatedImages.cpp src\Zip.cpp src\Project.cpp src\ProjectDefaults.cpp src\App.cpp src\Js.cpp src\Json.cpp src\Utf.cpp windowscodecs.lib shell32.lib ole32.lib user32.lib advapi32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\anim_test.exe tests\anim_test.cpp src\AnimatedImages.cpp src\App.cpp src\Json.cpp src\Utf.cpp windowscodecs.lib ole32.lib shell32.lib user32.lib advapi32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\media_test.exe tests\media_test.cpp src\Media.cpp src\Gfx.cpp src\App.cpp src\Json.cpp src\Utf.cpp d2d1.lib dwrite.lib windowscodecs.lib mfplat.lib mfreadwrite.lib mfuuid.lib winmm.lib ole32.lib shell32.lib user32.lib advapi32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\doctor_fonts_test.exe tests\doctor_fonts_test.cpp src\CodeDoctor.cpp src\SystemFonts.cpp src\Dialogs.cpp src\Updater.cpp src\NodeDefaults.cpp src\Form.cpp src\Gfx.cpp src\Icons.cpp src\Ui.cpp src\AssetFiles.cpp src\ProjectService.cpp src\Project.cpp src\ProjectDefaults.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\Importer.cpp src\RenpyParser.cpp src\Exporter.cpp src\SystemMessages.cpp src\Watermark.cpp src\Sdk.cpp src\SdkInstaller.cpp src\Net.cpp src\Zip.cpp src\App.cpp src\Js.cpp src\Json.cpp src\Utf.cpp d2d1.lib dwrite.lib windowscodecs.lib winhttp.lib bcrypt.lib comdlg32.lib uxtheme.lib ole32.lib shell32.lib user32.lib gdi32.lib advapi32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\color_picker_test.exe tests\color_picker_test.cpp || exit /b 1
cl %CL_OPTS% /Febuild\tests\watermark_test.exe tests\watermark_test.cpp src\Watermark.cpp src\Exporter.cpp src\SystemMessages.cpp src\Sdk.cpp src\App.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\ProjectDefaults.cpp src\Zip.cpp src\Js.cpp src\Json.cpp src\Utf.cpp shell32.lib ole32.lib user32.lib advapi32.lib bcrypt.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\plugin_manifest_test.exe tests\plugin_manifest_test.cpp src\PluginManifest.cpp src\GuiModel.cpp src\NodeDefaults.cpp src\RenpyCompiler.cpp src\Project.cpp src\ProjectDefaults.cpp src\App.cpp src\Js.cpp src\Json.cpp src\Utf.cpp shell32.lib ole32.lib user32.lib advapi32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\stage_sim_test.exe tests\stage_sim_test.cpp src\StageSim.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\ProjectDefaults.cpp src\App.cpp src\Js.cpp src\Json.cpp src\Utf.cpp shell32.lib ole32.lib user32.lib advapi32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\updater_test.exe tests\updater_test.cpp src\Updater.cpp src\Net.cpp src\Sdk.cpp src\App.cpp src\Json.cpp src\Utf.cpp winhttp.lib bcrypt.lib shell32.lib ole32.lib user32.lib advapi32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\account_test.exe tests\account_test.cpp src\Account.cpp src\Net.cpp src\Exporter.cpp src\SystemMessages.cpp src\Watermark.cpp src\Sdk.cpp src\App.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\ProjectDefaults.cpp src\Zip.cpp src\Js.cpp src\Json.cpp src\Utf.cpp winhttp.lib bcrypt.lib crypt32.lib shell32.lib ole32.lib user32.lib advapi32.lib || exit /b 1
cl %CL_OPTS% /Febuild\tests\collab_test.exe tests\collab_test.cpp src\CollabClient.cpp src\Account.cpp src\Net.cpp src\Sdk.cpp src\App.cpp src\Json.cpp src\Utf.cpp winhttp.lib bcrypt.lib crypt32.lib shell32.lib ole32.lib user32.lib advapi32.lib || exit /b 1
rem install_run: real SDK install into a folder (network, ~180 MB; run by hand)
cl %CL_OPTS% /Febuild\tests\install_run.exe tests\install_run.cpp src\SdkInstaller.cpp src\Net.cpp src\Zip.cpp src\Exporter.cpp src\SystemMessages.cpp src\Watermark.cpp src\Sdk.cpp src\Project.cpp src\App.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\ProjectDefaults.cpp src\Js.cpp src\Json.cpp src\Utf.cpp shell32.lib ole32.lib user32.lib advapi32.lib winhttp.lib bcrypt.lib || exit /b 1
rem export_run: native exporter, compared with the TypeScript one by tests\golden\export_run.mts + export_compare.mjs
cl %CL_OPTS% /Febuild\tests\export_run.exe tests\export_run.cpp src\Exporter.cpp src\SystemMessages.cpp src\Watermark.cpp src\Zip.cpp src\Sdk.cpp src\App.cpp src\RenpyCompiler.cpp src\PluginManifest.cpp src\ProjectDefaults.cpp src\Js.cpp src\Json.cpp src\Utf.cpp shell32.lib ole32.lib user32.lib advapi32.lib bcrypt.lib || exit /b 1

set "ROOT=%~1"
if "%ROOT%"=="" set "ROOT=%~dp0..\projects"
echo == JSON round trip
build\tests\json_roundtrip.exe "%ROOT%" || set FAILED=1
echo == Ren'Py compiler (golden)
build\tests\compile_golden.exe "%~dp0tests\golden\out" || set FAILED=1
echo == Ren'Py parser (golden)
build\tests\parse_golden.exe "%~dp0tests\golden" || set FAILED=1
echo == Asset files
build\tests\asset_files.exe || set FAILED=1
echo == ZIP
build\tests\zip_test.exe || set FAILED=1
echo == GUI preset ZIP
build\tests\gui_zip_test.exe || set FAILED=1
echo == Animated images
build\tests\anim_test.exe || set FAILED=1
echo == Media Foundation audio
build\tests\media_test.exe || set FAILED=1
echo == Code Doctor and System Fonts
build\tests\doctor_fonts_test.exe || set FAILED=1
echo == In-app Color Picker Math
build\tests\color_picker_test.exe || set FAILED=1
echo == Forensic Watermark and Tamper Detection
build\tests\watermark_test.exe || set FAILED=1
echo == Plugin Manifest, Nodes and GUI Layers
build\tests\plugin_manifest_test.exe || set FAILED=1
echo == Stage Preview Replay ^& Character Placement
build\tests\stage_sim_test.exe || set FAILED=1
echo == GitHub Auto-Updater
build\tests\updater_test.exe || set FAILED=1
echo == Account, ECDSA License ^& Watermark Gating
build\tests\account_test.exe || set FAILED=1
echo == Cloud Collaboration ^& Entity Merge
build\tests\collab_test.exe || set FAILED=1
rem The import golden (tests\golden\gen_import.mts) was made from the reference SDK next to this folder.
set "SDK="
for /d %%d in ("%~dp0..\*renpy-8.6.1-sdk") do set "SDK=%%~fd"
if not defined SDK goto :done
echo == Importer (golden)
build\tests\import_golden.exe "%~dp0tests\golden" "%SDK%" || set FAILED=1
:done
if defined FAILED exit /b 1
