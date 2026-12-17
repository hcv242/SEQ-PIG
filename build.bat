@echo off
rem Builds SEQ-P.vst3 on Windows and installs it to C:\Program Files\Common Files\VST3
rem Needs: Git, CMake, and Visual Studio (free Community edition) with "Desktop development with C++".
setlocal
cd /d "%~dp0"

where cmake >nul 2>nul || (
  echo CMake not found. Install it from https://cmake.org/download/ and tick "Add CMake to the PATH".
  goto :fail
)

echo == Configuring ^(first run downloads JUCE, about a minute^)
cmake -B build -A x64 || goto :fail

echo == Testing the sequencer engine
cmake --build build --config Release --target engine_tests || goto :fail
build\Release\engine_tests.exe || goto :fail

echo == Building the VST3
cmake --build build --config Release --target SEQ_PIG_VST3 || goto :fail

set "VST=%CD%\build\SEQ_PIG_artefacts\Release\VST3\SEQ-P.vst3"
if not exist "%VST%" (
  echo Built plugin not found at %VST%
  goto :fail
)

set "DEST=%CommonProgramFiles%\VST3"
echo == Installing to %DEST% ^(Windows asks for permission^)
echo    Close Live first if SEQ-P is loaded: Windows can't replace a plugin that is in use.
powershell -NoProfile -Command "try { $p = Start-Process -ErrorAction Stop -Verb RunAs -Wait -PassThru -FilePath cmd -ArgumentList '/c', 'if not exist \"%DEST%\" mkdir \"%DEST%\" & robocopy \"%VST%\" \"%DEST%\SEQ-P.vst3\" /MIR /R:2 /W:1 /NFL /NDL /NJH /NJS & if errorlevel 8 (exit 1) else (exit 0)'; exit $p.ExitCode } catch { exit 1 }"
if errorlevel 1 (
  echo.
  echo The plugin was built but NOT installed ^(permission refused, or Live is using SEQ-P^).
  echo Close Live and run build.bat again, or copy this folder into %DEST% yourself:
  echo   %VST%
  pause
  exit /b 1
)

echo.
echo Done. Installed: %DEST%\SEQ-P.vst3
echo In Live: Options ^> Preferences ^> Plug-Ins ^> "Use VST3 Plug-In System Folders" on, then Rescan.
echo If Live had SEQ-P open, reload it ^(or restart Live^) to get the new version.
pause
exit /b 0

:fail
echo.
echo Build failed - see the messages above.
pause
exit /b 1
